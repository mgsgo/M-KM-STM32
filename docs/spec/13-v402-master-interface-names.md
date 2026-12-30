# 13 - Firmware 4.02: names of the two MASTER interfaces

Since 4.01 the MASTER is a composite USB device with two interfaces (interface 0 = keyboard/mouse link,
interface 1 = XVC JTAG, see [12](12-v401-master-descriptors.md)). Windows shows one device entry per
interface, and both used the product name USB-KM Master. Firmware 4.02 gives each interface its own
name through the `iInterface` field of the interface descriptor, so the Device Manager lists two different names.
Nothing else changes: endpoints, the BOS descriptor, the MS OS 2.0 set and the GUIDs are those of 12.

## 1. What changes

| Item | 4.01 | 4.02 |
|---|---|---|
| Version word | 0x0401 | 0x0402 |
| MASTER bcdDevice | 0x0110 | 0x0120 |
| Interface 0 `iInterface` | 0 (none) | 4: `USB-KM Master (KM link)` |
| Interface 1 `iInterface` | 0 (none) | 5: `USB-KM Master (XVC JTAG)` |
| Configuration descriptor | 55 bytes | 55 bytes, only the two `iInterface` bytes differ |
| String indices 4 and 5 | not used by the MASTER | the two names above (index 4 of the bootloader is its own image) |
| BOS, MS OS 2.0 set, GUIDs, endpoints, SLAVE, bootloader | | unchanged |

bcdDevice is raised because Windows keeps the device entries per VID, PID and bcdDevice: with the new value the
two entries are created again with the new names. The old entries of a MASTER that was seen with 4.01 or 4.02-before-names stay in the
Device Manager as hidden devices and can be removed there.

## 2. Descriptors (golden bytes)

All bytes below come from `gen_v402_descriptors.py` (`python -I gen_v402_descriptors.py`), which builds them from
the USB 2.0 field layouts with the helpers of `gen_vectors.py`. The BOS descriptor and the MS OS 2.0 set of
4.02 are the ones in spec 12.

#### MASTER 4.02 device (bcdUSB 0x0201, bcdDevice 0x0120) (18 bytes)

```
0000: 12 01 01 02 00 00 00 40 09 12 02 00 20 01 01 02
0010: 03 01
```

#### MASTER 4.02 configuration (55 bytes)

```
0000: 09 02 37 00 02 01 00 80 32 09 04 00 00 02 FF 00
0010: 00 04 07 05 01 02 40 00 00 07 05 82 02 40 00 00
0020: 09 04 01 00 02 FF 00 00 05 07 05 03 02 40 00 00
0030: 07 05 84 02 40 00 00
```

| String | Descriptor |
|---|---|
| 4 `USB-KM Master (KM link)` (48 bytes) | `30 03 55 00 53 00 42 00 2D 00 4B 00 4D 00 20 00 4D 00 61 00 73 00 74 00 65 00 72 00 20 00 28 00 4B 00 4D 00 20 00 6C 00 69 00 6E 00 6B 00 29 00` |
| 5 `USB-KM Master (XVC JTAG)` (50 bytes) | `32 03 55 00 53 00 42 00 2D 00 4B 00 4D 00 20 00 4D 00 61 00 73 00 74 00 65 00 72 00 20 00 28 00 58 00 56 00 43 00 20 00 4A 00 54 00 41 00 47 00 29 00` |
