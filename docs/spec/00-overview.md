# 00 - Overview

This specification describes the USB-KM keyboard/mouse sharing system so that every
component can be re-implemented from it alone. It covers three firmware images and their
behaviour, the wire protocol, the USB descriptors, and the host programs for Windows and Linux.

The files are:

| File | Content |
|---|---|
| 00-overview.md | system, roles, glossary, naming rules, list of verbatim artifact names |
| 01-usb-ids-and-strings.md | VID/PID, bcd values, strings, serial number text, WinUSB GUIDs |
| 02-flash-map-and-boot-handshake.md | flash map, device-ID page, serial selection, boot decision, application obligations |
| 03-bootloader-dfu.md | the DFU bootloader: USB device, DFU state machine, flash programming, LED, reset |
| 04-wire-protocol.md | frame format, CRC, parser, all message types, flags, status record |
| 05-firmware-master.md | MASTER role: UART links, target selection, buttons, USB vendor interface, watchdogs |
| 06-firmware-slave.md | SLAVE role: HID composite device, report queues, feature commands, link probing |
| 07-hid-and-descriptors.md | every descriptor as golden hex bytes, including both 162-byte MS OS 2.0 sets |
| 08-usbkmhost-windows.md | Windows tray program (PC A role, SLAVE PC role, waiting role) |
| 09-usbkmhost-linux.md | Linux SLAVE PC daemon, udev rule, installer, autostart entry |
| 10-interop-with-existing-host-tools.md | external interfaces that existing scripts and tools depend on |
| 11-test-vectors.md | CRC, frames, status records, parser resync cases, register values |
| 12-v401-master-descriptors.md | firmware 4.01: the MASTER as a composite device with an XVC JTAG interface, golden descriptors |
| gen_v401_descriptors.py | stand-alone generator for the bytes in 12 (`python -I gen_v401_descriptors.py`) |
| gen_vectors.py | stand-alone generator for all golden bytes in 07 and 11 (`python -I gen_vectors.py`) |

Every file ends with a list of open points. An open point is something that looks surprising
or ambiguous, or an old behaviour that should change.

## 1. System

```
 PC A (keyboard + mouse attached)                      PC B / C / D (controlled PCs)
   host program, "PC A role"                            host program, "SLAVE PC role" (optional)
      |  USB full speed, vendor bulk interface (WinUSB)            ^
      v                                                            |  USB full speed, HID composite
   MASTER board  --UART ch1--> SLAVE1 board ---------------------> PC B
     (STM32F103) --UART ch2--> SLAVE2 board ---------------------> PC C
                 --UART ch3--> SLAVE3 board ---------------------> PC D
   UART: 1 Mbit/s 8N1, TX/RX crossed, common GND, no power line between boards
```

- The MCU has no USB host. The keyboard and mouse stay on PC A. The PC A host program
  captures them with low-level hooks and sends HID-style reports to the MASTER over USB.
- The MASTER owns the **target**: 0 = PC A itself, 1..3 = SLAVE n. Keyboard, mouse and consumer
  reports go to the target SLAVE only.
- A SLAVE appears to its PC as a normal HID keyboard + mouse + consumer-control device. It also
  works in BIOS and on the login screen, and needs no software on that PC. The optional SLAVE PC
  host program can ask for control to go back to PC A.
- **One firmware image** serves both boards. A strap pin read at power-up selects MASTER or
  SLAVE (05, 06). A separate **bootloader** (03) occupies the start of flash on every board and
  updates the application over USB DFU.
- **One Windows host program** serves every PC. It picks its role from the board attached to
  that PC (08). The Linux program implements only the SLAVE PC role (09).

## 2. Hardware summary (STM32F103C8 "Blue Pill" class boards, including clone parts)

| Signal | Pin | Notes |
|---|---|---|
| Role strap | PB8 | input with internal pull-up, read only at power-up: low = MASTER, open = SLAVE |
| UART ch1 | PA9 TX / PA10 RX (USART1) | the only UART used by a SLAVE; MASTER link to SLAVE1 |
| UART ch2 | PA2 TX / PA3 RX (USART2) | MASTER only, to SLAVE2 |
| UART ch3 | PB10 TX / PB11 RX (USART3) | MASTER only, to SLAVE3 |
| Target buttons (MASTER) | PB9 = PC A, PB5 = SLAVE1, PB14 = SLAVE2, PB15 = SLAVE3 | to GND, internal pull-up |
| Bootloader button | PB13 | to GND, internal pull-up, only sampled by the bootloader at reset |
| LED | PC13 | active low |
| USB | PA11 (D-), PA12 (D+) | fixed 1.5 kOhm D+ pull-up on the board; PA12 is pulled low briefly to force re-enumeration |
| SWD | PA13, PA14 | reserved |

Other notes:
- Clocks: 8 MHz HSE crystal to 72 MHz, with an HSI fallback to 48 MHz (02, 03, 05).
- Clone parts read the 96-bit unique ID as all zeros. The bootloader then generates and stores
  a device ID (02).

## 3. Glossary

| Term | Meaning |
|---|---|
| PC A | the PC with the physical keyboard/mouse and the MASTER board |
| SLAVE PC | a PC that has a SLAVE board plugged in (PC B, C, D) |
| target | which PC currently receives input: 0 = PC A, n = SLAVE n (1..3) |
| ready (SLAVE n) | the MASTER hears SLAVE n *and* SLAVE n reports it is enumerated by its PC |
| frame | one wire-protocol message (04) |
| status record | the 16-byte payload the MASTER sends to PC A (04 section 6) |
| device-ID page | the flash page at 0x08001C00 that holds a generated 96-bit ID (02) |
| entry-request marker | BKP_DR1 = 0x424C, written by the application to enter the bootloader |
| boot-pending marker | BKP_DR2 = 0xB007, written by the bootloader before starting the application |
| version word | 16-bit firmware version: high byte = major, low byte = minor; shown as "major.minor" with the minor as two decimal digits (0x0301 -> "3.01") |

## 4. Naming rules used in this spec

- Wire-protocol message types and flag bits have neutral names defined once in 04. Other files
  use only those names, together with the numeric value where it matters.
- Registers have their public ST RM0008 names (RCC_CR, BKP_DR1, USB_EPnR, ...). USB, HID and
  DFU items have their standard names (GET_DESCRIPTOR, SET_REPORT, DFU_DNLOAD, dfuIDLE, ...).
- The existing host tools that the new code must stay compatible with are referred to by role
  (10): "the DFU flashing tool", "the SLAVE bootloader-entry tool", "the MASTER protocol test
  tool", "the end-to-end loop test", "the SWD programming script".

## 5. Externally visible names that must be kept verbatim

These are interface facts: users, scripts or the OS see them.

| Item | Value |
|---|---|
| USB manufacturer string | `USB-KM Project` |
| USB product strings | `USB-KM Bootloader`, `USB-KM Master`, `USB-KM Slave` |
| DFU interface string | `Application Flash` |
| Bootloader WinUSB DeviceInterfaceGUID | `{6E1A4D3B-8F2C-4A57-9B11-3D5C7E9A0F24}` |
| MASTER WinUSB DeviceInterfaceGUID | `{8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5}` |
| Windows executable | `UsbKmHost.exe` |
| Windows settings file | `UsbKmHost.ini` (next to the exe) |
| Windows logs | `UsbKmHost-diag.log`, `UsbKmHost-diag.log.old`, `UsbKmHost.log` (next to the exe) |
| Windows single-instance mutex | `UsbKmHost.SingleInstance` |
| Windows scheduled task name | `UsbKmHost` |
| Windows per-user Run value name | `UsbKmHost` under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` |
| Windows command-line switches | `/log`, `/looptest`, `/autostart`, `/install [DOMAIN\user]`, `/uninstall` |
| Linux executable | `usbkmhost` (installed to `/usr/local/bin/usbkmhost`) |
| Linux config directory | `$XDG_CONFIG_HOME/usbkmhost` or `$HOME/.config/usbkmhost` |
| Linux files in it | `usbkmhost.ini`, `usbkmhost.lock`, `usbkmhost-diag.log`, `usbkmhost-diag.log.old` |
| Linux udev rule file | `/etc/udev/rules.d/99-usb-km.rules` |
| Linux autostart entry | `~/.config/autostart/usbkmhost.desktop` |
| Linux installer script (named in user messages) | `install.sh`, run as `sudo ./install.sh` |
| Linux sub-commands | `--autostart` (also `/autostart`), `status`, `pca`, `bootloader`, `stop`, `-h`, `--help` |

## 6. Component versions referenced by host checks

- The firmware version word in the analysed sources is **0x0301** ("3.01"). The project notes
  say that boards in the field run 3.00 (0x0300) and that 3.01 was only built (01 open points).
- The host programs require at least 0x0101 on a SLAVE for "back to PC A". Their messages say
  the MASTER needs at least "2.01" for that feature, and "2.00" for the status-record protocol.
- The Linux program reports its own version text as `1.00`.

## Open points

1. The version word: see section 6. Decide which value the new firmware reports. It must be
   at least 0x0101 for the host "back to PC A" check.
2. Some older documents and one source comment list the MASTER SLAVE2/SLAVE3 buttons as PB6/PB7.
   The firmware uses PB14/PB15, and this spec follows the firmware.
3. VID 0x1209 with PIDs 0x0001..0x0003 are pid.codes *test* PIDs. They are fine for private
   use, but must be replaced before public distribution. Every host-side match (01, 08, 09, 10)
   must change at the same time.
