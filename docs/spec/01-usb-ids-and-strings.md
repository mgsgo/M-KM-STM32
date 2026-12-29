# 01 - USB IDs, strings and serial numbers

All three USB personalities are full-speed devices on the STM32F103 USB peripheral.
EP0 is 64 bytes for all of them. The full descriptor bytes are in 07.

## 1. Identity table

| Field | Bootloader | MASTER application | SLAVE application |
|---|---|---|---|
| idVendor | 0x1209 | 0x1209 | 0x1209 |
| idProduct | 0x0001 | 0x0002 | 0x0003 |
| bcdDevice | 0x0100 | 0x0100 | 0x0100 |
| bcdUSB | 0x0201 | 0x0201 | 0x0200 |
| BOS descriptor | yes (33 bytes, MS OS 2.0 platform capability) | yes (identical bytes) | none (requests for type 15 are stalled) |
| MS OS 2.0 descriptor set | 162 bytes, GUID below | 162 bytes, GUID below | none |
| Windows driver | WinUSB, bound automatically | WinUSB, bound automatically | inbox HID drivers |
| Device class/subclass/protocol | 0/0/0 | 0/0/0 | 0/0/0 |
| bMaxPacketSize0 | 64 | 64 | 64 |
| iManufacturer / iProduct / iSerialNumber | 1 / 2 / 3 | 1 / 2 / 3 | 1 / 2 / 3 |
| bNumConfigurations | 1 | 1 | 1 |
| Configuration | value 1, bus powered (bmAttributes 0x80), bMaxPower 50 (100 mA), iConfiguration 0 | same | same |
| Interfaces | 1: DFU mode (FE/01/02), iInterface 4 | 1: vendor (FF/00/00), iInterface 0, EP 0x01 bulk OUT 64 + EP 0x82 bulk IN 64 | 3: HID keyboard (03/01/01), HID mouse (03/01/02), HID misc (03/00/00), each with one interrupt IN EP (0x81/0x82/0x83, 8 bytes, bInterval 1) |

The bootloader and the application never run at the same time. The PID tells a host which
one is running.

## 2. Strings

All strings are UTF-16LE. The descriptor length is 2 + 2 x characters, with no terminator.

| Index | Bootloader | MASTER | SLAVE |
|---|---|---|---|
| 0 | LANGID list: one entry, 0x0409 (bytes `04 03 09 04`) | same | same |
| 1 | `USB-KM Project` | `USB-KM Project` | `USB-KM Project` |
| 2 | `USB-KM Bootloader` | `USB-KM Master` | `USB-KM Slave` |
| 3 | serial (24 hex chars, section 3) | serial | serial |
| 4 | `Application Flash` (DFU interface) | - (stall) | - (stall) |
| other | stall | stall | stall |

- The language ID in wIndex of a string request is ignored.
- A request for a string index beyond the table is answered with a STALL on EP0.
- If a string were longer than the internal buffer it would be truncated. The bootloader can
  return at most 39 characters, the applications at most 31. All defined strings fit.

## 3. Serial number text

The serial is 96 bits taken as three 32-bit words W0, W1, W2. Each word is printed as 8
upper-case hexadecimal digits, most significant nibble first, and the three are concatenated:
`%08X%08X%08X` of (W0, W1, W2). The result is always 24 characters from `0-9A-F`.

Choosing the words (details in 02):
1. Read the hardware unique ID: three 32-bit little-endian words at 0x1FFFF7E8, 0x1FFFF7EC
   and 0x1FFFF7F0. The UID is **valid** if (W0 | W1 | W2) != 0 *and* (W0 & W1 & W2) != 0xFFFFFFFF.
   If valid, use it.
2. Otherwise use the three ID words from the device-ID page (02), if that page is valid.
3. Otherwise:
   - the **bootloader** generates an ID once, stores it in the device-ID page and uses it (02);
   - an **application** uses all zeros, so the serial text is `000000000000000000000000`.

Clone parts read the UID as all zeros, so on those parts the serial comes from the device-ID
page. The bootloader and the application on the same board must always produce the same
serial text. Host tools select a board by serial (10).

## 4. WinUSB GUIDs (MS OS 2.0 DeviceInterfaceGUIDs property)

| Device | DeviceInterfaceGUID (registry text, braces included) |
|---|---|
| Bootloader | `{6E1A4D3B-8F2C-4A57-9B11-3D5C7E9A0F24}` |
| MASTER | `{8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5}` |

The PC A host program finds the MASTER by enumerating present device interfaces of the MASTER
GUID (08). The GUID string goes into the MS OS 2.0 set in upper case, exactly as shown.

## 5. MS OS 2.0 retrieval (bootloader and MASTER)

- The BOS descriptor contains one platform capability: UUID D8DD60DF-4589-4CC7-9CD2-659D9E648A9F,
  dwWindowsVersion 0x06030000 (Windows 8.1), wMSOSDescriptorSetTotalLength 162,
  bMS_VendorCode **0x20**, bAltEnumCode 0.
- Windows then issues a vendor request with bmRequestType 0xC0, bRequest 0x20 and
  wIndex 0x0007 (MS_OS_20_DESCRIPTOR_INDEX). The device answers with the 162-byte set,
  truncated to wLength. wValue is not checked.
- The device answers only when bmRequestType is exactly 0xC0, bRequest 0x20 and wIndex 7.
  Any other vendor-type request is stalled.
- The set is device-scope (no configuration or function subset headers). It holds:
  - a set header: wLength 10, type 0, Windows 8.1, wTotalLength 162;
  - a Compatible ID descriptor: wLength 20, type 3, CompatibleID `WINUSB` padded with zeros
    to 8 bytes, SubCompatibleID 8 zero bytes;
  - a Registry Property descriptor: wLength 132, type 4, wPropertyDataType 7 (REG_MULTI_SZ),
    property name `DeviceInterfaceGUIDs` (42 bytes including the UTF-16 NUL),
    wPropertyDataLength 80, data = the GUID text, a UTF-16 NUL, then a second UTF-16 NUL.
- The two sets differ only in the 38 GUID characters. Golden bytes are in 07.

## Open points

1. The vendor code 0x20 and the GUIDs must stay the same as long as old host tools or
   installed Windows device entries are in use. Windows caches MS OS 2.0 results per
   VID/PID/bcdDevice. If the descriptor set changes, bcdDevice should change too, or the cached
   entry must be removed.
2. The SLAVE answers GET_DESCRIPTOR(BOS) with a STALL. That is fine because its bcdUSB is 0x0200.
3. An application on a clone part whose device-ID page was never written reports the all-zero
   serial. This happens when the board was programmed by SWD and the bootloader never ran its
   USB mode (02). Several such boards would then be indistinguishable to the host tools.
