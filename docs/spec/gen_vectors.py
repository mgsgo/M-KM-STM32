#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
"""
Golden-byte generator for the USB-KM specification (docs/spec).

Produces, from the tables in this file only:
  * USB descriptors (device, configuration, BOS, strings, HID class, HID report)
  * the two 162-byte Microsoft OS 2.0 descriptor sets
  * CRC-8 vectors, wire-protocol frame examples, parser resync cases
  * status-record samples, info-page sample, clock/baud register values

Run:  python -I gen_vectors.py            (prints everything as Markdown)
      python -I gen_vectors.py --check    (assertions only, exit code 0 = OK)

Every number here is restated in the spec text; if the two ever disagree,
the spec text (01..11) is authoritative and this script must be fixed.
"""
import struct
import sys

# --------------------------------------------------------------------------
# Constants (see 01-usb-ids-and-strings.md, 04-wire-protocol.md)
# --------------------------------------------------------------------------
VID = 0x1209
PID_BOOT, PID_MASTER, PID_SLAVE = 0x0001, 0x0002, 0x0003
BCD_DEVICE = 0x0100
MSOS_VENDOR_CODE = 0x20
MSOS_SET_LEN = 162
DFU_XFER = 1024
GUID_BOOT = "{6E1A4D3B-8F2C-4A57-9B11-3D5C7E9A0F24}"
GUID_MASTER = "{8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5}"
EXAMPLE_SERIAL = "0123456789ABCDEF01234567"   # synthetic, not a real board

FRAME_START = 0xA5
MAX_PAYLOAD = 16
VERSION_WORD_SAMPLE = 0x0301

# Wire-protocol type codes (neutral names, see 04-wire-protocol.md)
T = {
    "KBD_REPORT": 0x01, "MOUSE_REPORT": 0x02, "ALL_UP": 0x03,
    "LINK_BEAT": 0x04, "CONSUMER_REPORT": 0x05,
    "STATUS_POLL": 0x10, "MASTER_TO_BOOT": 0x11, "SLAVE_TO_BOOT_FWD": 0x12,
    "TARGET_SET": 0x13, "SLAVE_TO_BOOT": 0x20,
    "SLAVE_REPORT": 0x81, "MASTER_REPORT": 0x82, "BACK_TO_PC_A": 0x83,
}


def lo(v):
    return v & 0xFF


def hi(v):
    return (v >> 8) & 0xFF


# --------------------------------------------------------------------------
# Descriptor tables
# --------------------------------------------------------------------------
def device_descriptor(bcd_usb, pid):
    return bytes([18, 0x01, lo(bcd_usb), hi(bcd_usb), 0x00, 0x00, 0x00, 64,
                  lo(VID), hi(VID), lo(pid), hi(pid), lo(BCD_DEVICE), hi(BCD_DEVICE),
                  1, 2, 3, 1])


def config_header(total, n_if):
    return bytes([9, 0x02, lo(total), hi(total), n_if, 1, 0, 0x80, 50])


def interface(num, n_ep, cls, sub, proto, str_index):
    return bytes([9, 0x04, num, 0, n_ep, cls, sub, proto, str_index])


def endpoint(addr, attr, size, interval):
    return bytes([7, 0x05, addr, attr, lo(size), hi(size), interval])


def boot_config():
    func = bytes([9, 0x21, 0x0F, lo(255), hi(255), lo(DFU_XFER), hi(DFU_XFER), 0x10, 0x01])
    body = interface(0, 0, 0xFE, 0x01, 0x02, 4) + func
    return config_header(9 + len(body), 1) + body


def master_config():
    body = (interface(0, 2, 0xFF, 0x00, 0x00, 0) +
            endpoint(0x01, 0x02, 64, 0) + endpoint(0x82, 0x02, 64, 0))
    return config_header(9 + len(body), 1) + body


# HID report descriptors (SLAVE)
RD_KEYBOARD = bytes([
    0x05, 0x01,        # Usage Page (Generic Desktop)
    0x09, 0x06,        # Usage (Keyboard)
    0xA1, 0x01,        # Collection (Application)
    0x05, 0x07,        #   Usage Page (Keyboard/Keypad)
    0x19, 0xE0,        #   Usage Minimum (0xE0)
    0x29, 0xE7,        #   Usage Maximum (0xE7)
    0x15, 0x00,        #   Logical Minimum (0)
    0x25, 0x01,        #   Logical Maximum (1)
    0x75, 0x01,        #   Report Size (1)
    0x95, 0x08,        #   Report Count (8)
    0x81, 0x02,        #   Input (Data,Var,Abs)        modifiers
    0x95, 0x01,        #   Report Count (1)
    0x75, 0x08,        #   Report Size (8)
    0x81, 0x01,        #   Input (Const)               reserved byte
    0x95, 0x05,        #   Report Count (5)
    0x75, 0x01,        #   Report Size (1)
    0x05, 0x08,        #   Usage Page (LEDs)
    0x19, 0x01,        #   Usage Minimum (1)
    0x29, 0x05,        #   Usage Maximum (5)
    0x91, 0x02,        #   Output (Data,Var,Abs)       5 LED bits
    0x95, 0x01,        #   Report Count (1)
    0x75, 0x03,        #   Report Size (3)
    0x91, 0x01,        #   Output (Const)              pad
    0x95, 0x06,        #   Report Count (6)
    0x75, 0x08,        #   Report Size (8)
    0x15, 0x00,        #   Logical Minimum (0)
    0x26, 0xFF, 0x00,  #   Logical Maximum (255)
    0x05, 0x07,        #   Usage Page (Keyboard/Keypad)
    0x19, 0x00,        #   Usage Minimum (0)
    0x2A, 0xFF, 0x00,  #   Usage Maximum (255)
    0x81, 0x00,        #   Input (Data,Array,Abs)      6 key slots
    0xC0,              # End Collection
])

RD_MOUSE = bytes([
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01,    # Generic Desktop, Mouse, Collection (Application)
    0x09, 0x01, 0xA1, 0x00,                # Usage (Pointer), Collection (Physical)
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05,    # Buttons 1..5
    0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x03, 0x81, 0x01,    # 3 pad bits
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31,    # X, Y
    0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F,    # Logical -32767..32767
    0x75, 0x10, 0x95, 0x02, 0x81, 0x06,    # 2 x 16 bit, Input (Data,Var,Rel)
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7F,    # Wheel -127..127
    0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0x05, 0x0C, 0x0A, 0x38, 0x02,          # Consumer page, AC Pan (0x0238)
    0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06,
    0xC0, 0xC0,
])

RD_IF2 = bytes([
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01,    # Consumer, Consumer Control, Collection (Application)
    0x85, 0x01,                            # Report ID 1
    0x15, 0x00, 0x26, 0xFF, 0x03,          # Logical 0..0x3FF
    0x19, 0x00, 0x2A, 0xFF, 0x03,          # Usage 0..0x3FF
    0x75, 0x10, 0x95, 0x01, 0x81, 0x00,    # 1 x 16 bit, Input (Data,Array,Abs)
    0xC0,
    0x06, 0x00, 0xFF, 0x09, 0x01, 0xA1, 0x01,   # Vendor page 0xFF00, Usage 1, Collection (Application)
    0x85, 0x02,                            # Report ID 2
    0x15, 0x00, 0x26, 0xFF, 0x00,          # Logical 0..255
    0x75, 0x08, 0x95, 0x07,                # 7 x 8 bit
    0x09, 0x01, 0xB1, 0x02,                # Usage 1, Feature (Data,Var,Abs)
    0xC0,
])


def hid_class_descriptor(rd):
    return bytes([9, 0x21, 0x11, 0x01, 0x00, 1, 0x22, lo(len(rd)), hi(len(rd))])


def slave_config():
    body = b""
    for num, sub, proto, rd, ep in ((0, 1, 1, RD_KEYBOARD, 0x81),
                                    (1, 1, 2, RD_MOUSE, 0x82),
                                    (2, 0, 0, RD_IF2, 0x83)):
        body += interface(num, 1, 0x03, sub, proto, 0) + hid_class_descriptor(rd) + endpoint(ep, 0x03, 8, 1)
    return config_header(9 + len(body), 3) + body


MSOS20_PLATFORM_UUID = bytes([0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C,
                              0x9C, 0xD2, 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F])
WIN81 = 0x06030000


def bos():
    cap = (bytes([28, 0x10, 0x05, 0x00]) + MSOS20_PLATFORM_UUID +
           struct.pack("<IHBB", WIN81, MSOS_SET_LEN, MSOS_VENDOR_CODE, 0))
    return bytes([5, 0x0F]) + struct.pack("<HB", 5 + len(cap), 1) + cap


def utf16z(s):
    return s.encode("utf-16-le") + b"\x00\x00"


def msos20_set(guid):
    name = utf16z("DeviceInterfaceGUIDs")
    data = guid.encode("utf-16-le") + b"\x00\x00" + b"\x00\x00"     # REG_MULTI_SZ: string + empty string
    prop = struct.pack("<HHH", 10 + len(name) + len(data), 0x0004, 7)
    prop += struct.pack("<H", len(name)) + name + struct.pack("<H", len(data)) + data
    compat = struct.pack("<HH", 20, 0x0003) + b"WINUSB\x00\x00" + bytes(8)
    total = 10 + len(compat) + len(prop)
    header = struct.pack("<HHIH", 10, 0x0000, WIN81, total)
    return header + compat + prop


def string_descriptor(text):
    b = text.encode("utf-16-le")
    return bytes([2 + len(b), 0x03]) + b


LANGID = bytes([4, 0x03, 0x09, 0x04])


# --------------------------------------------------------------------------
# Wire protocol
# --------------------------------------------------------------------------
def _crc_table(poly=0x07):
    table = []
    for index in range(256):
        value = index
        for _ in range(8):
            carry = value & 0x80
            value = (value << 1) & 0xFF
            if carry:
                value ^= poly
        table.append(value)
    return table


CRC_TABLE = _crc_table()


def checksum(data, start=0):
    """CRC-8, poly 0x07, init 0, MSB first, no final XOR (table driven)."""
    value = start
    for octet in data:
        value = CRC_TABLE[value ^ octet]
    return value


def encode_frame(kind, payload=b""):
    payload = bytes(payload)
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("payload too long")
    covered = bytes((kind, len(payload))) + payload
    return b"".join((bytes((FRAME_START,)), covered, bytes((checksum(covered),))))


def decode_stream(data):
    """Reference receiver; returns [(type, payload), ...]. Rules: 04-wire-protocol.md section 2."""
    delivered = []
    phase, kind, want, got, run = "hunt", 0, 0, bytearray(), 0
    for octet in data:
        if phase == "hunt":
            phase = "kind" if octet == FRAME_START else "hunt"
        elif phase == "kind":
            kind, run, phase = octet, checksum((octet,)), "size"
        elif phase == "size":
            if octet > MAX_PAYLOAD:
                phase = "kind" if octet == FRAME_START else "hunt"
            else:
                want, got, run = octet, bytearray(), checksum((octet,), run)
                phase = "body" if want else "check"
        elif phase == "body":
            got.append(octet)
            run = checksum((octet,), run)
            if len(got) == want:
                phase = "check"
        else:
            phase = "hunt"
            if octet == run:
                delivered.append((kind, bytes(got)))
    return delivered

def s16(v):
    return struct.pack("<h", v)


def mouse_payload(buttons, dx, dy, wheel, pan):
    return bytes([buttons]) + s16(dx) + s16(dy) + struct.pack("<bb", wheel, pan)


def status_record(mflags, target, slaves):
    p = bytes([mflags, target, lo(VERSION_WORD_SAMPLE), hi(VERSION_WORD_SAMPLE)])
    for state, leds, vword in slaves:
        p += bytes([state, leds, lo(vword), hi(vword)])
    return p


# --------------------------------------------------------------------------
# Misc numbers
# --------------------------------------------------------------------------
INFO_MAGIC = 0x4E53314B


def info_page(ids):
    check = (~(INFO_MAGIC ^ ids[0] ^ ids[1] ^ ids[2])) & 0xFFFFFFFF
    return struct.pack("<5I", INFO_MAGIC, *ids, check), check


def serial_text(words):
    return "".join("%08X" % w for w in words)


def uid_valid(words):
    a = words[0] | words[1] | words[2]
    m = words[0] & words[1] & words[2]
    return a != 0 and m != 0xFFFFFFFF


def boot_mouse_split(dx, dy):
    """Intended boot-protocol behaviour: send at most +-127 per report, carry the rest."""
    out = []
    while dx or dy:
        sx = max(-127, min(127, dx))
        sy = max(-127, min(127, dy))
        out.append((sx, sy))
        dx -= sx
        dy -= sy
    return out


# --------------------------------------------------------------------------
# Output helpers
# --------------------------------------------------------------------------
def hexdump(b, width=16):
    lines = []
    for o in range(0, len(b), width):
        chunk = b[o:o + width]
        lines.append("%04X: %s" % (o, " ".join("%02X" % x for x in chunk)))
    return "\n".join(lines)


def hexline(b):
    return " ".join("%02X" % x for x in b)


def block(title, b):
    print("#### %s (%d bytes)\n" % (title, len(b)))
    print("```\n" + hexdump(b) + "\n```\n")


def checks():
    assert len(boot_config()) == 27
    assert len(master_config()) == 32
    assert len(slave_config()) == 84
    assert len(bos()) == 33
    assert len(msos20_set(GUID_BOOT)) == MSOS_SET_LEN
    assert len(msos20_set(GUID_MASTER)) == MSOS_SET_LEN
    assert (len(RD_KEYBOARD), len(RD_MOUSE), len(RD_IF2)) == (65, 79, 48)
    assert checksum(b"123456789") == 0xF4
    assert encode_frame(T["STATUS_POLL"]) == bytes([0xA5, 0x10, 0x00, checksum([0x10, 0x00])])
    assert len(status_record(0, 0, [(0, 0, 0)] * 3)) == 16
    two = encode_frame(1, bytes(8)) + encode_frame(0x10)
    assert decode_stream(two) == [(1, bytes(8)), (0x10, b"")]
    assert boot_mouse_split(300, 0) == [(127, 0), (127, 0), (46, 0)]


def main():
    checks()
    if "--check" in sys.argv:
        print("all checks passed")
        return

    print("## Descriptors\n")
    block("Device descriptor, bootloader (bcdUSB 0x0201)", device_descriptor(0x0201, PID_BOOT))
    block("Device descriptor, MASTER (bcdUSB 0x0201)", device_descriptor(0x0201, PID_MASTER))
    block("Device descriptor, SLAVE (bcdUSB 0x0200)", device_descriptor(0x0200, PID_SLAVE))
    block("Configuration descriptor set, bootloader", boot_config())
    block("Configuration descriptor set, MASTER", master_config())
    block("Configuration descriptor set, SLAVE", slave_config())
    block("BOS descriptor (bootloader and MASTER, identical)", bos())
    block("MS OS 2.0 descriptor set, bootloader", msos20_set(GUID_BOOT))
    block("MS OS 2.0 descriptor set, MASTER", msos20_set(GUID_MASTER))
    block("HID report descriptor, SLAVE interface 0 (keyboard)", RD_KEYBOARD)
    block("HID report descriptor, SLAVE interface 1 (mouse)", RD_MOUSE)
    block("HID report descriptor, SLAVE interface 2 (consumer + vendor feature)", RD_IF2)
    for i, rd in enumerate((RD_KEYBOARD, RD_MOUSE, RD_IF2)):
        block("HID class descriptor, SLAVE interface %d" % i, hid_class_descriptor(rd))
    block("String 0 (LANGID list)", LANGID)
    for idx, s in ((1, "USB-KM Project"), (2, "USB-KM Bootloader"), (2, "USB-KM Master"), (2, "USB-KM Slave"),
                   (3, EXAMPLE_SERIAL), (4, "Application Flash")):
        block("String %d \"%s\"" % (idx, s), string_descriptor(s))

    print("## CRC-8 (poly 0x07, init 0x00, no reflection, no final XOR)\n")
    print("| Input bytes | CRC |\n|---|---|")
    for data in (b"123456789", bytes([0x10, 0x00]), bytes([0x03, 0x00]), bytes([0x00]),
                 bytes([0xFF]), bytes([0xA5])):
        print("| `%s` | 0x%02X |" % (hexline(data), checksum(data)))
    print("\nFull table (index = crc ^ byte, value = next crc):\n```")
    for r in range(16):
        print(" ".join("%02X" % v for v in CRC_TABLE[r * 16:r * 16 + 16]))
    print("```\n")

    print("## Frames\n")
    print("| Example | Bytes on the wire |\n|---|---|")
    ex = [
        ("STATUS_POLL (keep-alive)", encode_frame(T["STATUS_POLL"])),
        ("TARGET_SET 0 (PC A)", encode_frame(T["TARGET_SET"], [0])),
        ("TARGET_SET 1 (SLAVE1)", encode_frame(T["TARGET_SET"], [1])),
        ("ALL_UP", encode_frame(T["ALL_UP"])),
        ("MASTER_TO_BOOT", encode_frame(T["MASTER_TO_BOOT"])),
        ("SLAVE_TO_BOOT_FWD slave 2", encode_frame(T["SLAVE_TO_BOOT_FWD"], [2])),
        ("SLAVE_TO_BOOT_FWD, empty payload (= slave 1)", encode_frame(T["SLAVE_TO_BOOT_FWD"])),
        ("SLAVE_TO_BOOT", encode_frame(T["SLAVE_TO_BOOT"])),
        ("KBD_REPORT key 'a' (0x04) down", encode_frame(T["KBD_REPORT"], [0, 0, 0x04, 0, 0, 0, 0, 0])),
        ("KBD_REPORT left shift + 'a'", encode_frame(T["KBD_REPORT"], [0x02, 0, 0x04, 0, 0, 0, 0, 0])),
        ("KBD_REPORT all up", encode_frame(T["KBD_REPORT"], bytes(8))),
        ("MOUSE_REPORT b=0 dx=+20 dy=+10", encode_frame(T["MOUSE_REPORT"], mouse_payload(0, 20, 10, 0, 0))),
        ("MOUSE_REPORT b=1 dx=-300 dy=+1 wheel=-1", encode_frame(T["MOUSE_REPORT"], mouse_payload(1, -300, 1, -1, 0))),
        ("MOUSE_REPORT b=0 dx=32767 dy=-32767 pan=+127", encode_frame(T["MOUSE_REPORT"], mouse_payload(0, 32767, -32767, 0, 127))),
        ("CONSUMER_REPORT Volume Up (0x00E9)", encode_frame(T["CONSUMER_REPORT"], [0xE9, 0x00])),
        ("CONSUMER_REPORT released (0)", encode_frame(T["CONSUMER_REPORT"], [0x00, 0x00])),
        ("LINK_BEAT not target", encode_frame(T["LINK_BEAT"], [0])),
        ("LINK_BEAT is target", encode_frame(T["LINK_BEAT"], [1])),
        ("SLAVE_REPORT cfg+link, LEDs=NumLock, fw 3.01",
         encode_frame(T["SLAVE_REPORT"], [0x05, 0x01, lo(VERSION_WORD_SAMPLE), hi(VERSION_WORD_SAMPLE)])),
        ("SLAVE_REPORT probe, link down, not enumerated", encode_frame(T["SLAVE_REPORT"], [0x00, 0x00, lo(VERSION_WORD_SAMPLE), hi(VERSION_WORD_SAMPLE)])),
        ("BACK_TO_PC_A", encode_frame(T["BACK_TO_PC_A"])),
    ]
    for name, f in ex:
        print("| %s | `%s` |" % (name, hexline(f)))
    print()

    print("## Status record samples (MASTER_REPORT payload, 16 bytes)\n")
    samples = [
        ("PC link up, target PC A, no SLAVE linked", 0x04, 0, [(0, 0, 0), (0, 0, 0), (0, 0, 0)]),
        ("PC link up, target SLAVE1 (by button); SLAVE1 ready (LEDs Num+Caps), SLAVE2 down, SLAVE3 linked not enumerated",
         0x05, 1, [(0x85, 0x03, 0x0301), (0x00, 0x00, 0x0000), (0x84, 0x00, 0x0301)]),
        ("refused request for SLAVE2, target stays PC A", 0x0C, 0, [(0x85, 0x00, 0x0301), (0x00, 0x00, 0x0000), (0x00, 0x00, 0x0000)]),
        ("SLAVE1 PC asked for PC A", 0x14, 0, [(0x85, 0x00, 0x0301), (0x00, 0x00, 0x0000), (0x00, 0x00, 0x0000)]),
        ("SLAVE1 ready but its PC suspended", 0x04, 0, [(0x87, 0x00, 0x0301), (0x00, 0x00, 0x0000), (0x00, 0x00, 0x0000)]),
    ]
    print("| Case | Payload | Full frame |\n|---|---|---|")
    for name, mf, tg, sl in samples:
        p = status_record(mf, tg, sl)
        print("| %s | `%s` | `%s` |" % (name, hexline(p), hexline(encode_frame(T["MASTER_REPORT"], p))))
    print()

    print("## Parser resync cases\n")
    print("| Input stream | Frames delivered (type, payload) |\n|---|---|")
    good = encode_frame(T["TARGET_SET"], [1])
    bad = bytearray(encode_frame(T["TARGET_SET"], [2]))
    bad[-1] ^= 0xFF
    cases = [
        ("noise then frame", bytes([0x00, 0x13, 0xFF]) + good),
        ("bad CRC then good frame", bytes(bad) + good),
        ("LEN byte 0x11 (>16) aborts, then good frame", bytes([0xA5, 0x13, 0x11]) + good),
        ("LEN byte 0xA5 restarts at TYPE (next byte taken as TYPE)", bytes([0xA5, 0x13, 0xA5]) + good[1:]),
        ("0xA5 right after start is taken as TYPE, not as a new start", bytes([0xA5]) + good),
        ("two frames back to back", good + encode_frame(T["STATUS_POLL"])),
    ]
    for name, s in cases:
        got = decode_stream(s)
        print("| %s: `%s` | %s |" % (name, hexline(s),
                                     ", ".join("(0x%02X, `%s`)" % (t, hexline(p)) for t, p in got) or "none"))
    print()

    print("## Info page sample (synthetic IDs)\n")
    ids = (0x01234567, 0x89ABCDEF, 0x01234567)
    raw, chk = info_page(ids)
    print("IDs 0x%08X 0x%08X 0x%08X -> check 0x%08X\n" % (ids + (chk,)))
    print("```\n" + hexdump(raw) + "\n```\n")
    print("Serial string: `%s`\n" % serial_text(ids))
    print("| UID words | valid |\n|---|---|")
    for w in ((0, 0, 0), (0xFFFFFFFF,) * 3, (0x00000001, 0, 0), (0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFFFF)):
        print("| %s | %s |" % (" ".join("%08X" % x for x in w), "yes" if uid_valid(w) else "no"))
    print()

    print("## Register values\n")
    hse = (7 << 18) | (1 << 16) | (4 << 8) | (2 << 14)
    hsi = (10 << 18) | (1 << 22) | (4 << 8) | (2 << 14)
    print("| Item | Value |\n|---|---|")
    print("| RCC_CFGR before PLL on, HSE path (PLLMUL x9, PLLSRC=HSE, PPRE1 /2, ADCPRE /6, USBPRE /1.5) | 0x%08X |" % hse)
    print("| RCC_CFGR before PLL on, HSI path (PLLMUL x12, PLLSRC=HSI/2, PPRE1 /2, ADCPRE /6, USBPRE /1) | 0x%08X |" % hsi)
    print("| FLASH_ACR | 0x00000012 |")
    for clk in (72_000_000, 36_000_000, 48_000_000, 24_000_000):
        print("| USART_BRR for 1 Mbit/s at PCLK %d MHz | %d (0x%04X) |" % (clk // 1_000_000, (clk + 500_000) // 1_000_000,
                                                                       (clk + 500_000) // 1_000_000))
    print("| SysTick reload at 72 MHz / 48 MHz | %d / %d |" % (72_000 - 1, 48_000 - 1))
    print("| USB COUNTn_RX for a 64-byte buffer (32-byte blocks, block count field 1) | 0x8400 |")
    print()

    print("## Boot-protocol mouse, intended split (carry remainder)\n")
    for dx, dy in ((300, 0), (-200, 50), (127, -128)):
        print("- dx=%d dy=%d -> %s" % (dx, dy, ", ".join("(%d, %d)" % r for r in boot_mouse_split(dx, dy))))
    print()


if __name__ == "__main__":
    main()
