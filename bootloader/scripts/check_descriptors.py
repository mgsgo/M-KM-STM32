# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
"""Compare the bootloader's constant USB descriptors with the golden bytes.

The golden bytes are parsed from docs/spec/07-hid-and-descriptors.md, the
descriptor locations come from the ELF symbol table (parsed here, no external
tools), and the bytes themselves are read from the raw .bin that is actually
programmed. Also checks the image size and the first two vector-table words.

Usage:
  python check_descriptors.py [--elf build/bootloader.elf]
                              [--bin build/bootloader.bin]
                              [--spec ../docs/spec/07-hid-and-descriptors.md]
Exit status 0 = all checks passed. Standard library only.
"""
import argparse
import os
import re
import struct
import sys

FLASH_BASE = 0x08000000
BOOT_AREA = 0x1C00          # bootloader pages 0..6
STACK_TOP = 0x20005000
SERIAL_DESC_LEN = 50        # 2 + 2 * 24 characters

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


# ---------------------------------------------------------------- spec parsing
def _hex_block_after(lines, heading_pred):
    """Bytes of the first ``` block that follows the heading matched by pred."""
    for i, line in enumerate(lines):
        if line.startswith("#") and heading_pred(line):
            j = i + 1
            while j < len(lines) and not lines[j].startswith("```"):
                j += 1
            if j >= len(lines):
                break
            out = bytearray()
            j += 1
            while j < len(lines) and not lines[j].startswith("```"):
                m = re.match(r"\s*[0-9A-Fa-f]{4}:\s*(.*)$", lines[j])
                if not m:
                    raise ValueError("bad hex line: %r" % lines[j])
                out += bytes(int(t, 16) for t in m.group(1).split())
                j += 1
            return bytes(out)
    raise ValueError("heading not found in spec")


def _string_row(lines, first_cell_prefix):
    """Bytes of the string-descriptor table row whose first cell starts so."""
    in_section = False
    for line in lines:
        if line.startswith("## "):
            in_section = line.startswith("## 7.")
            continue
        if not in_section or not line.startswith("|"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) >= 2 and cells[0].startswith(first_cell_prefix):
            m = re.search(r"`([0-9A-Fa-f ]+)`\s*$", cells[-1])
            if m:
                return bytes(int(t, 16) for t in m.group(1).split())
    raise ValueError("string row %r not found in spec" % first_cell_prefix)


def golden_from_spec(path):
    with open(path, encoding="utf-8") as f:
        lines = f.read().splitlines()
    return {
        "bl_desc_device": _hex_block_after(
            lines, lambda l: l.startswith("#### Bootloader (bcdUSB")),
        "bl_desc_config": _hex_block_after(
            lines, lambda l: l.startswith("#### Bootloader (27 bytes)")),
        "bl_desc_bos": _hex_block_after(
            lines, lambda l: l.startswith("## 3. BOS descriptor")),
        "bl_desc_msos20": _hex_block_after(
            lines, lambda l: l.startswith("#### Bootloader, GUID")),
        "bl_desc_str0": _string_row(lines, "0 (LANGID"),
        "bl_desc_str1": _string_row(lines, "1 `USB-KM Project`"),
        "bl_desc_str2": _string_row(lines, "2 `USB-KM Bootloader`"),
        "bl_desc_str4": _string_row(lines, "4 `Application Flash`"),
    }


# ----------------------------------------------------------------- ELF parsing
def elf_symbols(path):
    """Return {name: (value, size)} from .symtab of a little-endian ELF32."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise ValueError("not a little-endian ELF32 file")
    e_shoff, = struct.unpack_from("<I", data, 0x20)
    e_shentsize, e_shnum = struct.unpack_from("<HH", data, 0x2E)
    sections = []
    for i in range(e_shnum):
        sh = struct.unpack_from("<IIIIIIIIII", data, e_shoff + i * e_shentsize)
        sections.append(sh)
    syms = {}
    for sh in sections:
        if sh[1] != 2:                      # SHT_SYMTAB
            continue
        strtab = sections[sh[6]]            # sh_link -> string table
        str_off = strtab[4]
        for k in range(sh[5] // 16):
            st_name, st_value, st_size, _info, _other, _shndx = \
                struct.unpack_from("<IIIBBH", data, sh[4] + k * 16)
            end = data.index(b"\0", str_off + st_name)
            name = data[str_off + st_name:end].decode("ascii", "replace")
            if name:
                syms.setdefault(name, (st_value, st_size))
    return syms


def hexdump(b):
    return " ".join("%02X" % x for x in b)


# ------------------------------------------------------------------------ main
def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--elf", default=os.path.join(ROOT, "build", "bootloader.elf"))
    ap.add_argument("--bin", default=os.path.join(ROOT, "build", "bootloader.bin"))
    ap.add_argument("--spec", default=os.path.join(
        ROOT, "..", "docs", "spec", "07-hid-and-descriptors.md"))
    args = ap.parse_args()

    golden = golden_from_spec(args.spec)
    syms = elf_symbols(args.elf)
    with open(args.bin, "rb") as f:
        image = f.read()

    failures = 0

    def report(ok, text):
        nonlocal failures
        print("%s  %s" % ("PASS" if ok else "FAIL", text))
        if not ok:
            failures += 1

    report(len(image) <= BOOT_AREA,
           "image size %d bytes <= %d (bootloader area)" % (len(image), BOOT_AREA))
    sp, pc = struct.unpack_from("<II", image, 0)
    report(sp == STACK_TOP, "initial SP 0x%08X == 0x%08X" % (sp, STACK_TOP))
    report((pc & 1) == 1 and FLASH_BASE <= (pc & ~1) < FLASH_BASE + len(image),
           "reset vector 0x%08X is Thumb and inside the image" % pc)

    for name, want in golden.items():
        if name not in syms:
            report(False, "%s: symbol missing from ELF" % name)
            continue
        addr, size = syms[name]
        off = addr - FLASH_BASE
        if size != len(want):
            report(False, "%s: size %d, spec %d" % (name, size, len(want)))
            continue
        if off < 0 or off + size > len(image):
            report(False, "%s: 0x%08X not inside the flash image" % (name, addr))
            continue
        got = image[off:off + size]
        if got == want:
            report(True, "%s: %d bytes at 0x%08X match spec 07" % (name, size, addr))
        else:
            report(False, "%s: bytes differ\n    got  %s\n    want %s"
                   % (name, hexdump(got), hexdump(want)))

    # The serial string descriptor is built in RAM; check its size only.
    if "serial_desc" in syms:
        size = syms["serial_desc"][1]
        report(size == SERIAL_DESC_LEN,
               "serial_desc (RAM): size %d == %d" % (size, SERIAL_DESC_LEN))
    else:
        report(False, "serial_desc: symbol missing from ELF")

    print("%s: %d check(s) failed" % ("FAILED" if failures else "OK", failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
