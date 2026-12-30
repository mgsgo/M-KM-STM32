# USB-KM: wired USB keyboard/mouse sharer (STM32F103 "Blue Pill")

One keyboard and mouse control up to four PCs. A **MASTER** Blue Pill is connected to the main PC
(PC A) over USB; it forwards keyboard and mouse input through UART links to up to three **SLAVE**
Blue Pills, each of which looks like a normal USB keyboard + mouse to its own PC. The target PC is
switched with a hotkey on PC A or with a push button on the carrier board.

Since firmware **4.01** the MASTER is also a **JTAG adapter for Vivado** (XVC), usable while the
keyboard and mouse sharing is running. See [Using Vivado](#using-vivado-xvc-firmware-401). Firmware **4.02** adds a
test picture on the OLED and the LCD of the carrier board ([`firmware/v402`](firmware/v402/README.md)).

Release notes of every version: [CHANGELOG.md](CHANGELOG.md).

This repository contains the complete software side:

| Folder | Contents | Licence |
|---|---|---|
| `bootloader/` | USB DFU 1.1 bootloader for the STM32F103C8 (WinUSB, no driver install on Windows) | MIT |
| `firmware/v400/` | One application image for MASTER and SLAVE (role picked by a strap pin), version 4.00 | MIT |
| `firmware/v401/` | Version 4.01: 4.00 plus the XVC JTAG function of the MASTER | MIT |
| `firmware/v402/` | Version 4.02: 4.01 plus a test picture on the carrier board's OLED and LCD | MIT |
| `tools/xvc/` | PC side of the JTAG function: XVC server for Vivado (Python) | MIT |
| `hardware/` | Carrier board (Blue Pill x4, OLED, SPI LCD): EasyEDA project, schematic PDF, Gerber, BOM, and a [hand-wiring guide](hardware/HAND-WIRING.md) | MIT |
| `images/` | Built bootloader and firmware binaries | MIT |
| `host-windows/` | `UsbKmHost.exe`: tray program for PC A (Windows 11, built with the C# compiler that ships with Windows) | MIT |
| `host-linux/` | `usbkmhost`: helper for a SLAVE PC on Linux (hidraw) | MIT |
| `include/` | Shared headers: USB IDs, flash layout, wire protocol, pins, register map, version | MIT |
| `docs/` | Behaviour specification (`docs/spec/`), hardware notes (`docs/hardware.md`), XVC description (`docs/xvc.md`) | MIT |
| `tests/` | Host tests of the wire protocol (C) | MIT |

The carrier board is in [`hardware/`](hardware/). Each firmware version has its own folder under
`firmware/`; hardware revisions are folders under `hardware/`.

## System overview

![USB-KM system overview](docs/figures/system-overview.svg)

How an input travels:

1. **PC A** has the keyboard and mouse. The Windows program `UsbKmHost.exe` captures them and sends the
   reports over USB (vendor bulk endpoints, WinUSB) to the **MASTER** board.
2. The MASTER keeps the **target**: PC A itself or SLAVE 1..3. The target changes with a push button on
   the board or a command from PC A. Reports go to the target SLAVE only, as CRC-protected frames on a
   UART link (1 Mbit/s).
3. The **SLAVE** queues the reports and sends them to its PC as a standard USB HID keyboard, mouse and
   consumer-control device. That PC needs no software, and the SLAVE also works in the BIOS.
4. Each SLAVE reports its state (link, USB enumerated, keyboard LEDs); the MASTER sends a status record
   to PC A every 100 ms.

## Firmware v400 block diagram

![Firmware v400 block diagram](docs/figures/firmware-blocks.svg)

- **One image for both roles.** The strap pin PB8 is read once at power-up: tied to GND = MASTER, open =
  SLAVE. A separate bootloader in the first 7 KB of flash updates the application over USB DFU.
- **Role code** (top): `master.c` and `slave.c` are the platform parts (USB device, buttons, main loop);
  `master_logic.c` makes the MASTER's decisions without touching hardware, so it is tested on a PC
  (`firmware/v400/tests`).
- **Common services** (middle): clock, GPIO, USB device engine and descriptors, UART driver and frame
  layer. USB is polled from the main loop; UART and the 1 ms SysTick use interrupts.
- **Shared headers** in `include/` define the frame format, USB identifiers, pins and registers once for
  the firmware, the bootloader and the tests.

The figures are SVG files in [`docs/figures/`](docs/figures/). Details are in the specification,
`docs/spec/00-overview.md`, 05 (MASTER) and 06 (SLAVE).

## Firmware v401 block diagram (with XVC)

![Firmware v401 block diagram](docs/figures/firmware-blocks-v401.svg)

Version 4.01 has the same layers as 4.00. The blue boxes are new: in the MASTER role `xvc.c` (protocol and
shift engine), `xvc_usb.c` (USB interface 1, bulk EP3 / EP4) and `jtag_io.c` / `jtag_hw.c` (TCK generation, SPI1 + DMA1
or bit-banging on PA4..PA7). The MASTER becomes a composite USB device; the SLAVE role is unchanged and never
touches the JTAG pins. The USB descriptors of 4.01 are in `docs/spec/12-v401-master-descriptors.md`, details of
the function in [`docs/xvc.md`](docs/xvc.md).

## Using Vivado (XVC, firmware 4.01)

![XVC overview](docs/figures/xvc-overview.svg)

The MASTER shows up as a composite USB device: interface 0 for the keyboard/mouse host program and interface 1
for JTAG. SLAVE boards do not have this function.

### Wiring (MASTER board, 3.3 V only)

| JTAG signal | STM32 pin | Direction |
|---|---|---|
| TCK | PA5 | board to target |
| TDI | PA7 | board to target |
| TDO | PA6 | target to board |
| TMS | PA4 | board to target |
| GND | GND | |

On the carrier boards these pins are on connector J10 (pins 3, 4, 5, 7 and GND on pin 1; A01 needs the PA6 jumper
for PA6, see `hardware/`). Do not connect the board's 3.3 V output to a powered target. The pins are shared with
the SPI connector for a display: connect either the display or the JTAG target, never both. Hand-wiring: see
[`hardware/HAND-WIRING.md`](hardware/HAND-WIRING.md).

### Start the server (PC with the MASTER)

Write `images/usbkm-firmware-4.01.bin` to the MASTER first. Windows needs Python 3 and nothing else (no driver,
no packages). On Linux or macOS install `pyusb` and `libusb-package` first (not tested there).

    python tools/xvc/xvc_bridge.py --list        boards found
    python tools/xvc/xvc_bridge.py --selftest    reads the IDCODE of the target
    python tools/xvc/xvc_bridge.py               server on localhost:2542, leave it running

### Connect from Vivado

GUI: *Hardware Manager* -> *Open target* -> *Open New Target* -> *Local server* -> *Add Xilinx Virtual
Cable* -> host `localhost`, port `2542`. Vivado does not find XVC cables by itself.

Tcl:

    open_hw_manager
    connect_hw_server
    open_hw_target -xvc_url localhost:2542
    set dev [lindex [get_hw_devices] 0]
    set_property PROGRAM.FILE {design.bit} $dev
    set_property PROBES.FILE {design.ltx} $dev
    program_hw_devices $dev
    refresh_hw_device $dev

Stop the server with Ctrl-C; the JTAG pins are released. If it was killed, run
`python tools/xvc/xvc_bridge.py --disable`.

### What was tested, and limits

- Vivado 2025.2.1 with an XC7K325T: detection, bitstream programming, ILA capture, and 14 programmings in a row
  while the keyboard and mouse sharing was in use. TCK is 9 MHz; lower it with `--tck` for long wires.
- It is slower than a dedicated cable (USB full speed): a compressed bitstream of about 1.3 MB took about 10 s.
- Programming the configuration flash (`.mcs`) has not been tested.
- The server has no authentication. It listens on `127.0.0.1`; use `--bind` only on a trusted network.

More in [`docs/xvc.md`](docs/xvc.md) and [`tools/xvc/README.md`](tools/xvc/README.md).

## Clean-room design

The code in this repository was written as a clean-room re-implementation of an earlier private
implementation of the same product. It is meant to be new code, not a copy, translation or edit
of that implementation, and it contains no code from any other project.

**Exception: the JTAG/XVC function** (`firmware/v401/src/xvc*`, `firmware/v401/src/jtag*`, `tools/xvc/`) is not
part of the clean-room rewrite. It was ported from the maintainer's own STM32F103 JTAG adapter project, which
also contains no third-party code (see `PROVENANCE.md`).

The process:

1. **Specification step.** One author read the earlier implementation and wrote only
   *behavioural facts* into `docs/spec/`: numeric constants, USB descriptor bytes, packet and flash
   layouts, state machines, timings and test vectors. The specification contains no source text
   and no code snippets of the earlier implementation.
2. **Implementation step.** The bootloader, firmware and both host programs were then written
   from `docs/spec/` and public standards (USB 2.0, HID, DFU 1.1, Microsoft OS 2.0 descriptors,
   the ST reference manual). The implementers were instructed not to open the earlier source
   code. This was a rule of the process; there is no technical record that proves it was kept.
   Where the specification had a gap, the gap and the decision taken are recorded in
   `docs/spec/_gaps.md`.
3. **Verification step.** The new builds were compared with the earlier builds for USB
   descriptor bytes and protocol bytes. A similarity scan then compared the identifiers, comment
   phrases and token sequences of the new code with the earlier code. Project-specific
   (distinctive) identifiers and comment wording that the new code shared with the earlier code
   were renamed or rewritten, and the scan was run again; common English words and
   abbreviations used as variable names (for example `data`, `len`, `buf`, `now`) were left as
   they are. Short code sequences that matched were restructured. The remaining hits are names
   defined by public APIs and standards (Win32/.NET, Linux UAPI, register and USB field names),
   protocol and hardware constants and byte tables fixed by the specification, code that an API
   dictates (`#include`/`using` lists, P/Invoke declarations, the HID request codes, the Linux
   key-code tables), and those common words. The scan and its results are kept with the
   maintainer's verification notes, outside this repository.

For transparency: large parts of the specification and of the code were produced with the help of
an AI coding assistant (Claude, by Anthropic) working under the maintainer's direction. The
maintainer is responsible for the content.

See `PROVENANCE.md` for the file-by-file origin statement and `THIRD_PARTY.md` for tools,
system components and licences.

## Licence

MIT, see `LICENSE`. Every source file carries an SPDX identifier. Nothing in this repository is
GPL/LGPL code; GNU tools are only used to build (listed in `THIRD_PARTY.md`). The program icon
`host-windows/res/UsbKmHost.ico` is original artwork made for this project, generated by
`host-windows/scripts/make_icon.ps1`, and is MIT licensed as well.

## USB identifiers (test PIDs)

VID `0x1209` is the pid.codes open-source vendor ID. The PIDs `0x0001` (bootloader), `0x0002`
(MASTER) and `0x0003` (SLAVE) are pid.codes **test** PIDs. They are meant for development and
personal use. **If you distribute devices, obtain your own PID** from <https://pid.codes> and
change it in `include/usb_ids.h` and in the host programs (`UsbIds` in
`host-windows/src/DeviceScan.cs`, `host-linux/src/slave.h`, `host-linux/udev/99-usb-km.rules`).
The USB manufacturer string of all three devices is `USB-KM Project`.

## Building

Nothing needs to be installed beyond a compiler for each target.

- **Bootloader and firmware** (needs `arm-none-eabi-gcc` and `make`):
  `make -C bootloader` and `make -C firmware/v400` (or `firmware/v401`, `firmware/v402`) with the toolchain on `PATH`, or
  `make -C bootloader TOOLCHAIN=<dir>/arm-none-eabi-` and
  `make -C firmware/v400 TOOLCHAIN=<dir>/arm-none-eabi-` otherwise. In both Makefiles `TOOLCHAIN` is
  the full tool prefix (directory plus `arm-none-eabi-`). Results are in `build/` (`.bin`,
  `.hex`). `make check` runs the descriptor check (Python 3, standard library only; add
  `PYTHON=python` where Python 3 is not called `python3`). Details in `bootloader/README.md`
  and `firmware/v400/README.md`, `firmware/v401/README.md`, `firmware/v402/README.md`.
- **Windows host program:** run `host-windows\build.cmd`. It uses the C# compiler of the .NET
  Framework 4.8 that is part of Windows 11, so no SDK or other installation is needed. The result is
  `host-windows\bin\UsbKmHost.exe` (with the program icon and file version 4.0.0.0). See
  `host-windows/README.md`.
- **Linux host program:** `make -C host-linux` (gcc, glibc, kernel headers only). See `host-linux/README.md`.
- **Host tests:** `make -C tests/c_proto_test` (shared C protocol header), `make -C firmware/v400/tests`, `make -C firmware/v401/tests` and `make -C firmware/v402/tests`
  (firmware logic on the host), `host-windows\tests\csharp_proto_test\build_and_run.cmd` (C#).

## Installing on hardware

A new Blue Pill has no bootloader. Write `bootloader/build/bootloader.bin` to address `0x08000000`
once with any SWD programmer, **without erasing the device-ID page at `0x08001C00`** (the bootloader
stores a generated serial number there). After that the application can be written over USB with any
DFU 1.1 host tool (VID/PID in `include/usb_ids.h`, transfer size 1024 bytes, application base
`0x08002000`); the bootloader enters DFU mode on request from the running firmware, on a quick
double reset, or when no valid application is present (`docs/spec/02-flash-map-and-boot-handshake.md`).
No host tool is bundled in this repository.

**Status:** firmware 4.00, 4.01 and 4.02 build without warnings and pass the descriptor checks. All were run on
hardware with one MASTER and one SLAVE board, 4.01 and 4.02 also with Vivado (see above); 4.02 also with the
OLED and the LCD of an A01 carrier board (orientation checked by eye). The second and third SLAVE ports have not
been tested.

## Built images

Ready-to-write binaries (bootloader 4.00, firmware 4.00, 4.01 and 4.02) are in [`images/`](images/README.md).

## Privacy note

`UsbKmHost.exe` can write a log of typed keys for debugging (`/log`). It is **off by default**; never
leave it on.

## Layout of the specification

`docs/spec/` starts with `00-overview.md`. `gen_vectors.py` regenerates the CRC, frame and
descriptor test data used by the tests.
