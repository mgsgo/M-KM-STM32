# 07 - Descriptors (golden bytes)

The old implementation built the MS OS 2.0 sets and the string descriptors at run time. All
bytes below come from `gen_vectors.py` (`python -I gen_vectors.py`), which builds them from the
field values given in 01, 03, 05 and 06. Its `--check` mode asserts the lengths. The serial
string shown is a synthetic example.

A device returns min(length, wLength) bytes of each descriptor.

## 1. Device descriptors

#### Bootloader (bcdUSB 0x0201) (18 bytes)
```
0000: 12 01 01 02 00 00 00 40 09 12 01 00 00 01 01 02
0010: 03 01
```

#### MASTER (bcdUSB 0x0201) (18 bytes)
```
0000: 12 01 01 02 00 00 00 40 09 12 02 00 00 01 01 02
0010: 03 01
```

#### SLAVE (bcdUSB 0x0200) (18 bytes)
```
0000: 12 01 00 02 00 00 00 40 09 12 03 00 00 01 01 02
0010: 03 01
```

## 2. Configuration descriptor sets

#### Bootloader (27 bytes)
```
0000: 09 02 1B 00 01 01 00 80 32 09 04 00 00 00 FE 01
0010: 02 04 09 21 0F FF 00 00 04 10 01
```

| Offset | Bytes | Meaning |
|---|---|---|
| 0 | 09 02 1B 00 01 01 00 80 32 | configuration: total 27, 1 interface, value 1, no string, bus powered, 100 mA |
| 9 | 09 04 00 00 00 FE 01 02 04 | interface 0 alt 0, 0 EPs, DFU mode (FE/01/02), iInterface 4 |
| 18 | 09 21 0F FF 00 00 04 10 01 | DFU functional: attributes 0x0F, detach timeout 255, transfer size 1024, DFU 1.10 |

#### MASTER (32 bytes)
```
0000: 09 02 20 00 01 01 00 80 32 09 04 00 00 02 FF 00
0010: 00 00 07 05 01 02 40 00 00 07 05 82 02 40 00 00
```

| Offset | Bytes | Meaning |
|---|---|---|
| 0 | 09 02 20 00 01 01 00 80 32 | total 32, 1 interface |
| 9 | 09 04 00 00 02 FF 00 00 00 | interface 0, 2 EPs, vendor class, no string |
| 18 | 07 05 01 02 40 00 00 | EP 0x01 OUT bulk 64 |
| 25 | 07 05 82 02 40 00 00 | EP 0x82 IN bulk 64 |

#### SLAVE (84 bytes)
```
0000: 09 02 54 00 03 01 00 80 32 09 04 00 00 01 03 01
0010: 01 00 09 21 11 01 00 01 22 41 00 07 05 81 03 08
0020: 00 01 09 04 01 00 01 03 01 02 00 09 21 11 01 00
0030: 01 22 4F 00 07 05 82 03 08 00 01 09 04 02 00 01
0040: 03 00 00 00 09 21 11 01 00 01 22 30 00 07 05 83
0050: 03 08 00 01
```

| Offset | Bytes | Meaning |
|---|---|---|
| 0 | 09 02 54 00 03 01 00 80 32 | total 84, 3 interfaces |
| 9 | 09 04 00 00 01 03 01 01 00 | IF0 keyboard, boot subclass, protocol 1 |
| 18 | 09 21 11 01 00 01 22 41 00 | HID 1.11, report descriptor 65 bytes |
| 27 | 07 05 81 03 08 00 01 | EP 0x81 interrupt IN 8, 1 ms |
| 34 | 09 04 01 00 01 03 01 02 00 | IF1 mouse, boot subclass, protocol 2 |
| 43 | 09 21 11 01 00 01 22 4F 00 | report descriptor 79 bytes |
| 52 | 07 05 82 03 08 00 01 | EP 0x82 interrupt IN 8, 1 ms |
| 59 | 09 04 02 00 01 03 00 00 00 | IF2 misc, no subclass/protocol |
| 68 | 09 21 11 01 00 01 22 30 00 | report descriptor 48 bytes |
| 77 | 07 05 83 03 08 00 01 | EP 0x83 interrupt IN 8, 1 ms |

The HID class descriptor requested with GET_DESCRIPTOR(0x21) on interface i is the 9 bytes at
offset 18 + 25 x i of this set:
- IF0: `09 21 11 01 00 01 22 41 00`
- IF1: `09 21 11 01 00 01 22 4F 00`
- IF2: `09 21 11 01 00 01 22 30 00`

## 3. BOS descriptor (bootloader and MASTER, identical, 33 bytes)
```
0000: 05 0F 21 00 01 1C 10 05 00 DF 60 DD D8 89 45 C7
0010: 4C 9C D2 65 9D 9E 64 8A 9F 00 00 03 06 A2 00 20
0020: 00
```

| Offset | Meaning |
|---|---|
| 0 | BOS header: length 5, type 0x0F, total 33, 1 capability |
| 5 | platform capability: length 28, type 0x10, capability 0x05, reserved 0 |
| 9 | MS OS 2.0 platform UUID D8DD60DF-4589-4CC7-9CD2-659D9E648A9F (little-endian GUID layout) |
| 25 | dwWindowsVersion 0x06030000 |
| 29 | wMSOSDescriptorSetTotalLength 162 (A2 00) |
| 31 | bMS_VendorCode 0x20 |
| 32 | bAltEnumCode 0 |

## 4. MS OS 2.0 descriptor sets (162 bytes each)

Retrieved with bmRequestType 0xC0, bRequest 0x20, wIndex 0x0007 (01 section 5).

#### Bootloader, GUID {6E1A4D3B-8F2C-4A57-9B11-3D5C7E9A0F24}
```
0000: 0A 00 00 00 00 00 03 06 A2 00 14 00 03 00 57 49
0010: 4E 55 53 42 00 00 00 00 00 00 00 00 00 00 84 00
0020: 04 00 07 00 2A 00 44 00 65 00 76 00 69 00 63 00
0030: 65 00 49 00 6E 00 74 00 65 00 72 00 66 00 61 00
0040: 63 00 65 00 47 00 55 00 49 00 44 00 73 00 00 00
0050: 50 00 7B 00 36 00 45 00 31 00 41 00 34 00 44 00
0060: 33 00 42 00 2D 00 38 00 46 00 32 00 43 00 2D 00
0070: 34 00 41 00 35 00 37 00 2D 00 39 00 42 00 31 00
0080: 31 00 2D 00 33 00 44 00 35 00 43 00 37 00 45 00
0090: 39 00 41 00 30 00 46 00 32 00 34 00 7D 00 00 00
00A0: 00 00
```

#### MASTER, GUID {8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5}
```
0000: 0A 00 00 00 00 00 03 06 A2 00 14 00 03 00 57 49
0010: 4E 55 53 42 00 00 00 00 00 00 00 00 00 00 84 00
0020: 04 00 07 00 2A 00 44 00 65 00 76 00 69 00 63 00
0030: 65 00 49 00 6E 00 74 00 65 00 72 00 66 00 61 00
0040: 63 00 65 00 47 00 55 00 49 00 44 00 73 00 00 00
0050: 50 00 7B 00 38 00 41 00 33 00 46 00 32 00 43 00
0060: 36 00 31 00 2D 00 35 00 42 00 37 00 45 00 2D 00
0070: 34 00 44 00 31 00 39 00 2D 00 41 00 32 00 43 00
0080: 34 00 2D 00 36 00 45 00 30 00 46 00 39 00 42 00
0090: 31 00 33 00 44 00 37 00 41 00 35 00 7D 00 00 00
00A0: 00 00
```

Layout, which is the same for both sets:

| Offset | Size | Field | Value |
|---|---|---|---|
| 0x00 | 10 | set header | wLength 10, wDescriptorType 0x0000, dwWindowsVersion 0x06030000, wTotalLength 162 |
| 0x0A | 20 | compatible ID | wLength 20, type 0x0003, `WINUSB\0\0`, 8 x 0 |
| 0x1E | 132 | registry property | wLength 132, type 0x0004, wPropertyDataType 7 |
| 0x24 | 2 | wPropertyNameLength | 42 |
| 0x26 | 42 | name | UTF-16LE `DeviceInterfaceGUIDs` + NUL |
| 0x50 | 2 | wPropertyDataLength | 80 |
| 0x52 | 80 | data | UTF-16LE GUID text (38 chars) + NUL + NUL |

## 5. HID report descriptors (SLAVE)

#### Interface 0, keyboard (65 bytes)
```
0000: 05 01 09 06 A1 01 05 07 19 E0 29 E7 15 00 25 01
0010: 75 01 95 08 81 02 95 01 75 08 81 01 95 05 75 01
0020: 05 08 19 01 29 05 91 02 95 01 75 03 91 01 95 06
0030: 75 08 15 00 26 FF 00 05 07 19 00 2A FF 00 81 00
0040: C0
```
Generic Desktop / Keyboard application collection:
- input: 8 modifier bits (usages E0..E7), 1 constant byte, 6 array bytes (usage and logical
  range 0..255, which includes LANG1/LANG2 0x90/0x91);
- output: 5 LED bits (LED page usages 1..5) + 3 pad bits.

Input report: 8 bytes. Output report: 1 byte.

#### Interface 1, mouse (79 bytes)
```
0000: 05 01 09 02 A1 01 09 01 A1 00 05 09 19 01 29 05
0010: 15 00 25 01 95 05 75 01 81 02 95 01 75 03 81 01
0020: 05 01 09 30 09 31 16 01 80 26 FF 7F 75 10 95 02
0030: 81 06 09 38 15 81 25 7F 75 08 95 01 81 06 05 0C
0040: 0A 38 02 15 81 25 7F 75 08 95 01 81 06 C0 C0
```
Mouse / Pointer:
- 5 buttons + 3 pad bits;
- X, Y: 16-bit relative, -32767..32767;
- Wheel: 8-bit relative, -127..127;
- Consumer AC Pan (0x0238): 8-bit relative, -127..127.

Report-protocol input report: 7 bytes. The boot-protocol report (3 bytes) is defined by the
HID boot specification, not by this descriptor.

#### Interface 2, consumer control + vendor feature (48 bytes)
```
0000: 05 0C 09 01 A1 01 85 01 15 00 26 FF 03 19 00 2A
0010: FF 03 75 10 95 01 81 00 C0 06 00 FF 09 01 A1 01
0020: 85 02 15 00 26 FF 00 75 08 95 07 09 01 B1 02 C0
```
- Collection 1: Consumer / Consumer Control, report ID 1, one 16-bit array field with usages
  0..0x3FF. Input report: 3 bytes including the ID.
- Collection 2: vendor usage page 0xFF00, usage 0x01, report ID 2, seven 8-bit feature fields
  (Data, Var, Abs), logical 0..255.
  - Feature report: 8 bytes including the ID.
  - On Windows: HIDP_CAPS.UsagePage = 0xFF00 and FeatureReportByteLength = 8.
  - On Linux: the descriptor contains the byte sequence `06 00 FF`, which the Linux host
    searches for (09).

## 6. HID report formats on the wire (summary)

| Report | Bytes |
|---|---|
| keyboard input (EP 0x81) | `mods, 00, k1, k2, k3, k4, k5, k6` |
| keyboard LED output (SET_REPORT, IF0, type Output) | `leds` (bit0 Num, bit1 Caps, bit2 Scroll, bit3 Compose, bit4 Kana) |
| mouse input, report protocol (EP 0x82) | `buttons&0x1F, dxL, dxH, dyL, dyH, wheel, pan` |
| mouse input, boot protocol (EP 0x82) | `buttons&0x07, dx(int8), dy(int8)` |
| consumer input (EP 0x83) | `01, usageL, usageH` |
| vendor feature GET (IF2, ID 2) | `02, verL, verH, slaveFlags, leds, isTarget, 00, 00` |
| vendor feature SET: bootloader | `02, B1, 42, 4C, 00, 00, 00, 00` |
| vendor feature SET: back to PC A | `02, C1, 50, 41, 00, 00, 00, 00` |

## 7. String descriptors

| Index / text | Bytes |
|---|---|
| 0 (LANGID 0x0409) | `04 03 09 04` |
| 1 `USB-KM Project` (30 bytes) | `1E 03 55 00 53 00 42 00 2D 00 4B 00 4D 00 20 00 50 00 72 00 6F 00 6A 00 65 00 63 00 74 00` |
| 2 `USB-KM Bootloader` (36 bytes) | `24 03 55 00 53 00 42 00 2D 00 4B 00 4D 00 20 00 42 00 6F 00 6F 00 74 00 6C 00 6F 00 61 00 64 00 65 00 72 00` |
| 2 `USB-KM Master` (28 bytes) | `1C 03 55 00 53 00 42 00 2D 00 4B 00 4D 00 20 00 4D 00 61 00 73 00 74 00 65 00 72 00` |
| 2 `USB-KM Slave` (26 bytes) | `1A 03 55 00 53 00 42 00 2D 00 4B 00 4D 00 20 00 53 00 6C 00 61 00 76 00 65 00` |
| 3 serial, example `0123456789ABCDEF01234567` (50 bytes) | `32 03 30 00 31 00 32 00 33 00 34 00 35 00 36 00 37 00 38 00 39 00 41 00 42 00 43 00 44 00 45 00 46 00 30 00 31 00 32 00 33 00 34 00 35 00 36 00 37 00` |
| 4 `Application Flash` (36 bytes, bootloader only) | `24 03 41 00 70 00 70 00 6C 00 69 00 63 00 61 00 74 00 69 00 6F 00 6E 00 20 00 46 00 6C 00 61 00 73 00 68 00` |

## Open points

1. The SLAVE mouse descriptor uses Consumer AC Pan for the horizontal wheel inside a Generic
   Desktop collection. Windows and Linux both accept this. Keep it byte-identical so existing
   PCs do not re-enumerate with different capabilities.
2. The keyboard input array allows usages up to 0xFF. Some hosts ignore usages above 0xE7, but
   LANG1/LANG2 (0x90/0x91) must be allowed.
