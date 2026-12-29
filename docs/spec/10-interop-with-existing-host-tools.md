# 10 - Interfaces that existing host tools rely on

Existing scripts and tools must keep working with the re-implemented firmware and host
programs. This file lists every external interface they use. Tools are named by role.

| Role name | What it is |
|---|---|
| DFU flashing tool | Python + pyusb/libusb; list / write / verify / read / reset over DFU |
| SLAVE bootloader-entry tool | Python + Windows hid.dll via ctypes; puts a running SLAVE into its bootloader |
| MASTER protocol test tool | Python + pyusb/libusb; status / select / keys / bootloader / slave-bootloader |
| end-to-end loop test | Python; drives the Windows host program in loop-test mode and parses its verbose log |
| SWD programming script | PowerShell + STM32CubeProgrammer CLI; programs bootloader + application, prints UID/serial |
| build make targets | firmware make targets that call the DFU flashing tool with `--serial <SN>` |
| dfu-util | generic DFU client, `dfu-util -d 1209:0001 -D image.bin` |

## 1. USB identity

| Tool | Match |
|---|---|
| DFU flashing tool | VID 0x1209, PID 0x0001; optional serial = iSerialNumber string, exact match; more than one match without `--serial` is an error |
| MASTER protocol test tool | VID 0x1209, PID 0x0002, first device |
| SLAVE bootloader-entry tool | HID interface paths containing `vid_1209&pid_0003` and `mi_02` (lower-case compare); optional serial via HidD_GetSerialNumberString, upper-case compare |
| Windows host (PC A role) | device interfaces of GUID {8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5} |
| Windows host (SLAVE PC role) | HID paths with `vid_1209&pid_0003` + `mi_02`, UsagePage >= 0xFF00, FeatureReportByteLength >= 6 |
| Linux host | hidraw uevent `HID_ID=0003:00001209:00000003`, report descriptor containing `06 00 FF`; sysfs idVendor `1209` / idProduct `0002` for MASTER presence |
| Windows host loop-test echo | raw-input device name containing `VID_1209&PID_0003` |

- The serial string format (24 upper-case hex characters, 01 section 3) must be identical in
  the bootloader and the application. Users pass the serial they see in one mode to a tool that
  runs in the other.
- The Windows host derives the MASTER serial from the WinUSB device path: the text between the
  2nd and 3rd `#` of `\\?\usb#vid_1209&pid_0002#<serial>#{guid}`.

## 2. DFU flashing tool and dfu-util (bootloader)

Every control transfer goes to interface 0 (wIndex 0) after set_configuration() and
claim_interface(0).

| Operation | Request |
|---|---|
| GETSTATUS | bmRequestType 0xA1, bRequest 3, wValue 0, wIndex 0, wLength 6; reads status = b0, poll = b1..b3 (24-bit LE), state = b4 |
| CLRSTATUS | 0x21 / 4, no data |
| ABORT | 0x21 / 6, no data |
| DNLOAD | 0x21 / 1, wValue = block index (0, 1, 2, ... wrapping at 0xFFFF), data <= 1024 |
| UPLOAD | 0xA1 / 2, wValue = block index, wLength = 1024 |
| DETACH | 0x21 / 0, wValue = 1000, no data; USB errors are ignored |

**Write sequence:**
1. GETSTATUS. If the state is 10, send CLRSTATUS; else if the state is not 2, send ABORT. Then
   GETSTATUS again; the state must be 2.
2. For each 1024-byte block i (the last one may be shorter): DNLOAD(i), with a 5 s timeout. If
   the transfer fails, the tool reads GETSTATUS and reports the status name. Then it polls
   GETSTATUS, sleeping max(poll, 1) ms between polls, until state 5. A state of 10 or a non-zero
   status aborts the write.
3. DNLOAD with wValue = number of blocks and no data.
4. **Exactly one GETSTATUS** follows, and only `status == 0` is checked. The device must finish
   programming the first 8 bytes inside that request and report OK (03 section 4.3).
5. The device restarts into the application on its own, about 200 ms later.

**Read/verify sequence:** clear to idle as in step 1. Then UPLOAD with increasing wValue until
enough bytes are read or a block comes back shorter than 1024. If the state is then 9, send
ABORT.

**Status names the tool prints:**

| Code | Name |
|---|---|
| 0x00 | OK |
| 0x03 | errWRITE |
| 0x04 | errERASE |
| 0x06 | errPROG |
| 0x07 | errVERIFY |
| 0x08 | errADDRESS |
| 0x09 | errNOTDONE |
| 0x0F | errSTALLEDPKT |

**State numbers the tool uses:** 2, 3, 4, 5, 6, 7, 9, 10.

**Image:** a raw binary linked at 0x08002000. Its offset 0 goes to 0x08002000.

`list` prints `VVVV:PPPP  SN=<serial>  <product string>`.

dfu-util uses wTransferSize (1024) from the functional descriptor and DFU 1.1 sequencing. It
works because the device ignores wValue and accepts sequential blocks (03 open point 1).

## 3. SLAVE bootloader-entry tool and SLAVE PC hosts (HID feature report)

- The tool opens each matching interface-2 collection (GENERIC_READ | GENERIC_WRITE, share
  read/write).
- It calls `HidD_GetFeature` with an 8-byte buffer, [0] = 2. If that fails, the path is not the
  vendor collection and is skipped. On Windows, interface 2 has two collections, `&col01`
  (consumer) and `&col02` (vendor), and only the vendor one answers.
- It then calls `HidD_SetFeature` with the 8 bytes `02 B1 42 4C 00 00 00 00`.
- It prints the firmware version as `<byte[2]>.<byte[1] as two digits>`. So GET_FEATURE byte 1 =
  version low byte and byte 2 = version high byte (06 section 7.4).
- Feature report contract (must not change):
  - report ID 2, total length **8**;
  - GET returns `[2, ver lo, ver hi, slave flags, LED byte, selected, 0, 0]`;
  - SET `[2, B1, 'B', 'L', ...]` enters the bootloader within about 20 ms;
  - SET `[2, C1, 'P', 'A', ...]` starts "back to PC A".
- Version gate used by the hosts: "back to PC A" is offered only if the version word >= 0x0101.

## 4. MASTER protocol test tool (vendor bulk interface)

- It does set_configuration(), claim_interface(0), writes frames to **EP 0x01** and reads
  **EP 0x82** with 64-byte reads and a 500 ms timeout.
- Its parser works **per read**:
  - it only recognises frames that lie completely inside one 64-byte read;
  - it rescans byte by byte after a CRC mismatch.
  The MASTER must therefore send each MASTER_REPORT frame (20 bytes) as one complete IN
  transfer, never split across packets (05 section 9, item 6).
- `status`: writes STATUS_POLL, then reads up to 5 packets looking for MASTER_REPORT with
  LEN >= 16. It decodes:
  - master flags bit 0x01 (button), 0x08 (rejected), 0x04 (host alive);
  - target byte 1;
  - version bytes 2..3;
  - per SLAVE: state bit 0x80 (up), 0x01 (USB), 0x02 (suspended), LEDs, version.
- `select n`: TARGET_SET [n], waits 50 ms, then reads the status.
- `keys n`:
  1. TARGET_SET [n], wait 50 ms, read the status; it fails unless byte 1 == n.
  2. Then 3 times: KBD_REPORT `00 00 04 00 00 00 00 00`, 30 ms, KBD_REPORT all zero, 30 ms.
  3. Then TARGET_SET [0].
- `bootloader`: MASTER_TO_BOOT. `slavebl n`: SLAVE_TO_BOOT_FWD [n].
- The tool needs exclusive access, so the Windows host program must not be running.

## 5. End-to-end loop test (Windows host verbose log)

The test kills any running host, deletes `UsbKmHost.log` in the exe directory, and starts
`UsbKmHost.exe /log /looptest` (the exe is in the host's build output folder). It then injects
input with SendInput and polls the log with these regular expressions:

| Purpose | Regex / literal | Producer |
|---|---|---|
| MASTER opened | `MASTER connected` | **diag** line (08 section 5.2), which must also appear in the verbose log |
| SLAVE1 ready | `slave1 link=True usb=True` | verbose status line (08 section 4.5), .NET `True`/`False` spelling |
| LED value | `leds=0x([0-9A-F]{2})` (last match), later `leds=0x%02X` of value XOR 0x04 | verbose status line, upper-case hex |
| hotkey to SLAVE1 | `target -> SLAVE1` | diag line |
| key echo | `ECHO KEY scan=46 vk=0x91 down`, `ECHO KEY scan=64 vk=0x7C down` | echo logger (08 section 6.6) |
| mouse sent | `TX MOUSE b=0 dx=(-?\d+) dy=(-?\d+)` | link worker (08 section 5.1) |
| mouse received | `ECHO MOUSE dx=(-?\d+) dy=(-?\d+)` | echo logger |
| back to PC A | `target -> PC A` | diag line |

Behaviour the test checks:
- Scroll Lock forwarded and echoed by the SLAVE device.
- The PC's ScrollLock LED change travels SLAVE -> MASTER -> host, so a status record with the
  new LED byte must be produced and logged. A LED byte change must raise a status event.
- The sum of all TX MOUSE dx/dy equals the sum of all ECHO MOUSE dx/dy. This needs no motion
  loss end to end: Windows uses report protocol, and every report must be delivered.
- F13 (scan 0x64) is forwarded.

The hotkey is injected as VK_LCONTROL, VK_LMENU, VK_F12 down, then up in reverse order. The
default hotkey must stay Ctrl+Alt+F12.

The test stops early if the screen is locked, because hooks and SendInput do not work there.

## 6. SWD programming script

- Bootloader at 0x08000000. It is compared first and written only if different. Writing erases
  only the pages the bootloader binary covers (pages 0..3 for a binary under 4 KB), so the
  **device-ID page at 0x08001C00 is kept**. The bootloader binary must stay below 0x08001C00.
- Application at 0x08002000, written with verify.
- Reads:
  - 3 words at 0x1FFFF7E8 (UID);
  - the 16-bit flash size at 0x1FFFF7E0;
  - 5 words at 0x08001C00 (device-ID page).
- Derives the USB serial with the rules of 01/02:
  - UID valid -> UID hex;
  - else magic 0x4E53314B and a matching check -> ID words hex;
  - else "not generated yet".
  The device-ID page layout and check formula must not change.

## 7. Build make targets

- `dfu SERIAL=<sn>`, `dfu-master`, `dfu-slave` call the DFU flashing tool's `write <image>
  --serial <sn>`.
- The image is the raw application binary, one image for both roles.

## 8. Windows host files read by people and scripts

- `UsbKmHost-diag.log` and `UsbKmHost.log` in the exe directory, line format
  `yyyy-MM-dd HH:mm:ss.fff <text>` (08 section 11).
- `UsbKmHost.ini` keys `Hotkey`, `Role`.

## Open points

1. Any change to the serial text, the VID/PID, the feature report layout or length, the
   MASTER GUID, the DFU status/state numbers or the log line formats above breaks at least one
   existing tool.
2. The MASTER protocol test tool would miss a MASTER_REPORT that a new MASTER splits across two
   USB packets. Keep one complete frame per IN transfer.
3. The DFU flashing tool tolerates a USB error on DETACH because the device may reset before
   the status stage completes.
4. The end-to-end loop test starts the Windows host exe, and reads `UsbKmHost.log` next to it, at
   a fixed path relative to the repository root (the old host build-output folder). The new
   repository layout must either keep that location or the test must be updated with it.
   The names in this document are the current ones (`UsbKmHost.exe`, `UsbKmHost.log`,
   `UsbKmHost-diag.log`, `UsbKmHost.ini`, see `_gaps.md` WP8). The earlier program used other
   file names, so an existing loop test must be updated to these names as well as to the path.
