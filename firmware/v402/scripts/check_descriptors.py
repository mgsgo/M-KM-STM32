# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
"""Compare the constant USB descriptors in the firmware image with the golden
hex tables in docs/spec/07-hid-and-descriptors.md and docs/spec/12-v401-master-descriptors.md
(firmware 4.01 and 4.02: the MASTER BOS and MS OS 2.0 set come from 12), and docs/spec/13-v402-master-interface-names.md
(firmware 4.02: MASTER device and configuration descriptors, interface names), byte for byte.

The descriptor arrays are located by symbol name in the ELF symbol table.
Their bytes are taken twice - from the ELF section data and from the raw
firmware.bin at (address - 0x08002000) - and both must equal the spec.

Also checks the first 8 bytes of firmware.bin against the bootloader's
application validity rule (docs/spec/02 section 4).

Standard library only.  Usage:
    python -I check_descriptors.py --elf build/firmware.elf \
        --bin build/firmware.bin --spec ../../docs/spec/07-hid-and-descriptors.md \
        --spec ../../docs/spec/12-v401-master-descriptors.md \
        --spec ../../docs/spec/13-v402-master-interface-names.md
Exit code 0 = all checks passed.
"""

import argparse
import re
import struct
import sys

IMAGE_BASE = 0x08002000
IMAGE_END = 0x08010000

# symbol -> (kind, key) in the spec
#   ("block", heading text)  : "#### <heading>" followed by a ``` hex block
#   ("string", row label)    : row of the string table in section 7
EXPECT = [
    ("usbd_master_device",      ("block", "MASTER 4.02 device (bcdUSB 0x0201, bcdDevice 0x0120) (18 bytes)")),
    ("usbd_slave_device",       ("block", "SLAVE (bcdUSB 0x0200) (18 bytes)")),
    ("usbd_master_config",      ("block", "MASTER 4.02 configuration (55 bytes)")),
    ("usbd_slave_config",       ("block", "SLAVE (84 bytes)")),
    ("usbd_master_bos",         ("block", "MASTER 4.01 BOS (33 bytes)")),
    ("usbd_master_msos20",      ("block", "MASTER 4.01 MS OS 2.0 set (338 bytes)")),
    ("usbd_hid_report_kbd",     ("block", "Interface 0, keyboard (65 bytes)")),
    ("usbd_hid_report_mouse",   ("block", "Interface 1, mouse (79 bytes)")),
    ("usbd_hid_report_misc",    ("block", "Interface 2, consumer control + vendor feature (48 bytes)")),
    ("usbd_str_langid",         ("string", "0 (LANGID 0x0409)")),
    ("usbd_str_manufacturer",   ("string", "1 `USB-KM Project` (30 bytes)")),
    ("usbd_str_product_master", ("string", "2 `USB-KM Master` (28 bytes)")),
    ("usbd_str_product_slave",  ("string", "2 `USB-KM Slave` (26 bytes)")),
    ("usbd_str_master_if_km",   ("string", "4 `USB-KM Master (KM link)` (48 bytes)")),
    ("usbd_str_master_if_xvc",  ("string", "5 `USB-KM Master (XVC JTAG)` (50 bytes)")),
]

# HID class descriptors (GET_DESCRIPTOR 0x21) are served from inside the
# SLAVE configuration set at offset 18 + 25 * i.
HID_CLASS = [
    (0, "09 21 11 01 00 01 22 41 00"),
    (1, "09 21 11 01 00 01 22 4F 00"),
    (2, "09 21 11 01 00 01 22 30 00"),
]


# ---------------------------------------------------------------------------
# spec parsing
# ---------------------------------------------------------------------------
def hexbytes(text):
    return bytes(int(t, 16) for t in text.split())


def parse_spec(path):
    with open(path, encoding="utf-8") as f:
        lines = f.read().splitlines()

    blocks = {}
    i = 0
    while i < len(lines):
        line = lines[i]
        m = re.match(r"^#{3,4} (.+)$", line)
        if m:
            heading = m.group(1).strip()
            j = i + 1
            while j < len(lines) and lines[j].strip() == "":
                j += 1
            if j < len(lines) and lines[j].strip() == "```":
                data = bytearray()
                j += 1
                while j < len(lines) and lines[j].strip() != "```":
                    hm = re.match(r"^\s*[0-9A-Fa-f]{4}:\s*(.*)$", lines[j])
                    if hm:
                        data += hexbytes(hm.group(1))
                    j += 1
                blocks[heading] = bytes(data)
                i = j
        if line.startswith("## 3. BOS"):
            # the BOS block follows the section heading directly
            j = i + 1
            if j < len(lines) and lines[j].strip() == "```":
                data = bytearray()
                j += 1
                while j < len(lines) and lines[j].strip() != "```":
                    hm = re.match(r"^\s*[0-9A-Fa-f]{4}:\s*(.*)$", lines[j])
                    if hm:
                        data += hexbytes(hm.group(1))
                    j += 1
                blocks["__BOS__"] = bytes(data)
                i = j
        i += 1

    strings = {}
    for line in lines:
        m = re.match(r"^\|\s*(.+?)\s*\|\s*`([0-9A-Fa-f ]+)`\s*\|\s*$", line)
        if m:
            strings[m.group(1)] = hexbytes(m.group(2))
    return blocks, strings


# ---------------------------------------------------------------------------
# ELF32 little-endian reader
# ---------------------------------------------------------------------------
class Elf:
    def __init__(self, path):
        with open(path, "rb") as f:
            self.raw = f.read()
        if self.raw[:4] != b"\x7fELF" or self.raw[4] != 1 or self.raw[5] != 1:
            raise SystemExit("not a little-endian ELF32 file: %s" % path)
        (self.shoff,) = struct.unpack_from("<I", self.raw, 0x20)
        self.shentsize, self.shnum, self.shstrndx = struct.unpack_from("<HHH", self.raw, 0x2E)
        self.sections = []
        for k in range(self.shnum):
            off = self.shoff + k * self.shentsize
            name, typ, flags, addr, offset, size, link, info, align, entsize = \
                struct.unpack_from("<10I", self.raw, off)
            self.sections.append(dict(name_off=name, type=typ, flags=flags, addr=addr,
                                      offset=offset, size=size, link=link,
                                      entsize=entsize))
        shstr = self.sections[self.shstrndx]
        for s in self.sections:
            s["name"] = self._cstr(shstr["offset"] + s["name_off"])

    def _cstr(self, off):
        end = self.raw.index(b"\0", off)
        return self.raw[off:end].decode("ascii", "replace")

    def symbols(self):
        out = {}
        for s in self.sections:
            if s["type"] != 2:            # SHT_SYMTAB
                continue
            strtab = self.sections[s["link"]]
            for k in range(s["size"] // 16):
                name, value, size, info, other, shndx = \
                    struct.unpack_from("<IIIBBH", self.raw, s["offset"] + 16 * k)
                if name == 0:
                    continue
                out[self._cstr(strtab["offset"] + name)] = (value, size, shndx)
        return out

    def read(self, addr, size):
        for s in self.sections:
            if s["type"] == 1 and s["addr"] <= addr and addr + size <= s["addr"] + s["size"]:
                off = s["offset"] + (addr - s["addr"])
                return self.raw[off:off + size]
        return None


def hexdump(b):
    return " ".join("%02X" % x for x in b)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--elf", required=True)
    ap.add_argument("--bin", required=True)
    ap.add_argument("--spec", required=True, action="append",
                    help="spec file; may be given several times, later files add to earlier ones")
    args = ap.parse_args()

    blocks, strings = {}, {}
    for path in args.spec:
        b, s = parse_spec(path)
        blocks.update(b)
        strings.update(s)
    elf = Elf(args.elf)
    syms = elf.symbols()
    with open(args.bin, "rb") as f:
        image = f.read()

    failures = 0
    checks = 0

    def compare(label, addr, golden, size=None):
        nonlocal failures, checks
        checks += 1
        if size is not None and size != len(golden):
            print("FAIL %-26s size %d, spec %d" % (label, size, len(golden)))
            failures += 1
            return
        from_elf = elf.read(addr, len(golden))
        boff = addr - IMAGE_BASE
        from_bin = image[boff:boff + len(golden)] if 0 <= boff else b""
        ok = from_elf == golden and from_bin == golden
        if ok:
            print("ok   %-26s %3d bytes @ 0x%08X" % (label, len(golden), addr))
        else:
            failures += 1
            print("FAIL %-26s @ 0x%08X" % (label, addr))
            print("     spec: " + hexdump(golden))
            print("     elf : " + hexdump(from_elf or b""))
            print("     bin : " + hexdump(from_bin))

    for sym, (kind, key) in EXPECT:
        if kind == "block":
            golden = blocks.get(key)
        elif kind == "bos":
            golden = blocks.get("__BOS__")
        else:
            golden = strings.get(key)
        if golden is None or len(golden) == 0:
            print("FAIL %-26s golden table '%s' not found in spec" % (sym, key))
            failures += 1
            continue
        if sym not in syms:
            print("FAIL %-26s symbol not found in ELF" % sym)
            failures += 1
            continue
        addr, size, _ = syms[sym]
        compare(sym, addr, golden, size)

    if "usbd_slave_config" in syms:
        base = syms["usbd_slave_config"][0]
        for i, text in HID_CLASS:
            compare("HID class desc IF%d" % i, base + 18 + 25 * i, hexbytes(text))

    # Application validity rule (docs/spec/02 section 4)
    checks += 1
    sp, pc = struct.unpack_from("<II", image, 0)
    pc_addr = pc & ~1
    valid = (0x20000000 < sp <= 0x20010000 and sp % 4 == 0 and (pc & 1) == 1
             and 0x08002008 <= pc_addr < IMAGE_END)
    if valid and sp == 0x20005000:
        print("ok   vector table           SP=0x%08X PC=0x%08X (valid application)" % (sp, pc))
    else:
        failures += 1
        print("FAIL vector table           SP=0x%08X PC=0x%08X" % (sp, pc))

    checks += 1
    if IMAGE_BASE + len(image) <= IMAGE_END:
        print("ok   image size             %d bytes (limit %d)" % (len(image), IMAGE_END - IMAGE_BASE))
    else:
        failures += 1
        print("FAIL image size             %d bytes (limit %d)" % (len(image), IMAGE_END - IMAGE_BASE))

    print("%d checks, %d failures" % (checks, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
