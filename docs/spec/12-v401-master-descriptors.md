# 12 - Firmware 4.01: the MASTER with an XVC JTAG interface

Firmware 4.01 adds one function to the MASTER: a JTAG adapter for the Xilinx Virtual Cable (XVC)
protocol on a second USB interface. Everything else is as in 4.00. This file lists what changes
on the USB side and holds the golden descriptor bytes that `firmware/v401/scripts/check_descriptors.py`
compares with the image. The XVC protocol, the pins and the PC side are described in
[`../xvc.md`](../xvc.md).

## 1. What changes

| Item | 4.00 | 4.01 |
|---|---|---|
| Version word | 0x0400 | 0x0401 |
| MASTER USB device | one vendor interface, bulk 0x01 OUT and 0x82 IN | composite: interface 0 as before, interface 1 = XVC with bulk 0x03 OUT and 0x84 IN (64 bytes each) |
| MASTER bcdDevice | 0x0100 | 0x0110 |
| MASTER MS OS 2.0 set | 162 bytes, device scope | 338 bytes: one function subset per interface |
| WinUSB interface GUID, interface 0 | `{8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5}` | unchanged |
| WinUSB interface GUID, interface 1 | - | `{BD5F2C11-885E-4401-9CC7-0EC261709F84}` |
| Packet memory | EP0 .. EP2 | EP3 receive buffer at 0x140, EP4 transmit buffer at 0x180 (64 bytes each) |
| SLAVE, bootloader, wire protocol, protocol on interface 0 | | unchanged |
| Flash / static RAM of the image | about 9.2 KB / 3.3 KB | about 12.4 KB / 7.4 KB |

The product ID stays 0x0002. A PC that has already enumerated a 4.00 MASTER caches its MS OS 2.0
descriptor per VID, PID and bcdDevice; the new bcdDevice makes Windows read the new set. If a PC
still shows the old driver assignment, uninstall the device in the Device Manager and plug it in again.

## 2. Descriptors (golden bytes)

All bytes below come from `gen_v401_descriptors.py` (`python -I gen_v401_descriptors.py`), which builds
them from the USB 2.0 and Microsoft OS 2.0 field layouts with the helpers of `gen_vectors.py`.

#### MASTER 4.01 device (bcdUSB 0x0201, bcdDevice 0x0110) (18 bytes)

```
0000: 12 01 01 02 00 00 00 40 09 12 02 00 10 01 01 02
0010: 03 01
```

#### MASTER 4.01 configuration (55 bytes)

```
0000: 09 02 37 00 02 01 00 80 32 09 04 00 00 02 FF 00
0010: 00 00 07 05 01 02 40 00 00 07 05 82 02 40 00 00
0020: 09 04 01 00 02 FF 00 00 00 07 05 03 02 40 00 00
0030: 07 05 84 02 40 00 00
```

#### MASTER 4.01 BOS (33 bytes)

```
0000: 05 0F 21 00 01 1C 10 05 00 DF 60 DD D8 89 45 C7
0010: 4C 9C D2 65 9D 9E 64 8A 9F 00 00 03 06 52 01 20
0020: 00
```

#### MASTER 4.01 MS OS 2.0 set (338 bytes)

```
0000: 0A 00 00 00 00 00 03 06 52 01 08 00 01 00 00 00
0010: 48 01 08 00 02 00 00 00 A0 00 14 00 03 00 57 49
0020: 4E 55 53 42 00 00 00 00 00 00 00 00 00 00 84 00
0030: 04 00 07 00 2A 00 44 00 65 00 76 00 69 00 63 00
0040: 65 00 49 00 6E 00 74 00 65 00 72 00 66 00 61 00
0050: 63 00 65 00 47 00 55 00 49 00 44 00 73 00 00 00
0060: 50 00 7B 00 38 00 41 00 33 00 46 00 32 00 43 00
0070: 36 00 31 00 2D 00 35 00 42 00 37 00 45 00 2D 00
0080: 34 00 44 00 31 00 39 00 2D 00 41 00 32 00 43 00
0090: 34 00 2D 00 36 00 45 00 30 00 46 00 39 00 42 00
00A0: 31 00 33 00 44 00 37 00 41 00 35 00 7D 00 00 00
00B0: 00 00 08 00 02 00 01 00 A0 00 14 00 03 00 57 49
00C0: 4E 55 53 42 00 00 00 00 00 00 00 00 00 00 84 00
00D0: 04 00 07 00 2A 00 44 00 65 00 76 00 69 00 63 00
00E0: 65 00 49 00 6E 00 74 00 65 00 72 00 66 00 61 00
00F0: 63 00 65 00 47 00 55 00 49 00 44 00 73 00 00 00
0100: 50 00 7B 00 42 00 44 00 35 00 46 00 32 00 43 00
0110: 31 00 31 00 2D 00 38 00 38 00 35 00 45 00 2D 00
0120: 34 00 34 00 30 00 31 00 2D 00 39 00 43 00 43 00
0130: 37 00 2D 00 30 00 45 00 43 00 32 00 36 00 31 00
0140: 37 00 30 00 39 00 46 00 38 00 34 00 7D 00 00 00
0150: 00 00
```

### Structure of the MS OS 2.0 set

| Offset | Length | Content |
|---|---|---|
| 0 | 10 | set header: Windows 8.1, total length 338 |
| 10 | 8 | configuration subset header, configuration 0, length 328 |
| 18 | 8 | function subset header, first interface 0, length 160 |
| 26 | 20 | compatible ID `WINUSB` |
| 46 | 132 | registry property `DeviceInterfaceGUIDs` (REG_MULTI_SZ) with the interface 0 GUID |
| 178 | 8 | function subset header, first interface 1, length 160 |
| 186 | 20 | compatible ID `WINUSB` |
| 206 | 132 | registry property `DeviceInterfaceGUIDs` with the interface 1 GUID |

The BOS descriptor is the 33-byte one of 4.00 with the set length field changed from 162 to 338.
The vendor request that returns the set (0x20, index 7) is unchanged. The strings, the HID descriptors
of the SLAVE and the bootloader descriptors are as in 07.

## Open points

- A MASTER that was enumerated by an older firmware keeps its old driver assignment on some PCs
  (see section 1). Raising bcdDevice is the cure that was used; uninstalling the device is the fallback.
- The log of `UsbKmHost.exe` shows the instance ID of the USB interface instead of the board's serial
  number when the MASTER is a composite device. Cosmetic, the program works.
