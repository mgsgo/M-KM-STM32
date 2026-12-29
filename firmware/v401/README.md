<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 mgsgo -->

# USB-KM application firmware 4.01 (MASTER / SLAVE, MASTER with XVC JTAG)

Firmware 4.01 is [4.00](../v400/) plus one new function: the MASTER is also a **JTAG adapter for the
Xilinx Virtual Cable (XVC) protocol**, so Vivado can program and debug an FPGA through the MASTER board
while the keyboard and mouse sharing keeps running. The SLAVE role is unchanged and has no XVC code.

One firmware image for every USB-KM board (STM32F103C8 "Blue Pill" class). A strap on
**PB8** selects the role once at power-up:

| PB8 at power-up | Role | USB device |
|---|---|---|
| tied to GND | MASTER | composite, VID:PID 1209:0002, `USB-KM Master`: interface 0 = vendor bulk link to the PC program (as in 4.00), interface 1 = XVC JTAG (bulk 0x03 OUT / 0x84 IN) |
| open | SLAVE | HID composite keyboard + mouse + consumer/vendor feature, 1209:0003, `USB-KM Slave` |

The image runs behind the DFU bootloader (`../../bootloader`, the 4.00 bootloader is used unchanged) and
is linked at **0x08002000** (56 KB flash, 20 KB RAM). Firmware version word: **0x0401** ("4.01",
`include/version.h`).

This folder is self-contained: it has its own copy of the headers in `include/` (version, USB IDs and
the register map differ from the shared `../../include` of 4.00).

What the XVC function is, its pins, the USB protocol and the PC tools are described in
[`../../docs/xvc.md`](../../docs/xvc.md). The USB descriptors of 4.01 are in
[`../../docs/spec/12-v401-master-descriptors.md`](../../docs/spec/12-v401-master-descriptors.md).

## Differences from 4.00

| | 4.00 | 4.01 |
|---|---|---|
| MASTER USB | one vendor interface | composite: + XVC interface 1, MS OS 2.0 set of 338 bytes, bcdDevice 0x0110 |
| JTAG pins on J10 | not used | TCK PA5, TDI PA7, TDO PA6, TMS PA4, off until the PC enables them |
| New files | | `src/xvc.c`, `xvc.h`, `xvc_core.h`, `xvc_usb.c`, `jtag_io.c`, `jtag_io.h`, `jtag_hal.h`, `jtag_hw.c` |
| Changed files | | `master.c` (hooks), `usb_desc.c/.h`, `include/usb_ids.h`, `version.h`, `mcu_regs.h` (SPI1, DMA1, DWT) |
| Image size | text about 9.2 KB, bss about 3.2 KB | text about 12.4 KB, bss about 7.4 KB |
| PC program for keyboard/mouse | `UsbKmHost.exe` | the same program works unchanged |

## Building

Requirements: an `arm-none-eabi` GCC (tested with GCC 13.3 from STM32CubeIDE) and GNU make with
a POSIX shell, `mkdir` and `rm` on `PATH`. On Windows the make bundled with STM32CubeIDE has
all of these in its `tools/bin` folder.

```
make                                   # toolchain from PATH (arm-none-eabi-gcc ...)
make TOOLCHAIN=/path/to/bin/arm-none-eabi-
make check                             # descriptor check (needs Python 3)
make check PYTHON=python               # same, where Python 3 is called "python" (Windows)
make clean
```

`TOOLCHAIN` is the full tool prefix, exactly as in `bootloader/Makefile`: the directory of the
toolchain binaries followed by `arm-none-eabi-`. Use forward slashes on Windows.

Outputs in `build/`:

| File | Use |
|---|---|
| `firmware.bin` | raw image for the DFU bootloader (offset 0 = 0x08002000) |
| `firmware.hex` | Intel HEX with absolute addresses, for SWD programming |
| `firmware.elf`, `firmware.map` | debugging, size analysis |

The build uses `-Wall -Wextra` (plus `-Wshadow -Wstrict-prototypes -Wmissing-prototypes`) and
is expected to produce no warnings. It links with `-nostdlib` and without libgcc; `memcpy` and
`memset` are provided in `src/mem.c`, and the 64-bit divisions of the TCK calculation are done by a
small routine in `src/jtag_io.c`.

Typical size (GCC 13.3, `-Os`): text about 12.4 KB, data 36 bytes, bss about 7.4 KB. Of the bss,
4 KB are the two shift vectors of the XVC function; `-DXVC_MAX_VEC=1024u` halves them.

## Flashing

- Over USB with the bootloader: `dfu-util -d 1209:0001 -D build/firmware.bin`, or any DFU 1.1 tool
  (VID:PID 1209:0001, transfer size 1024, application base 0x08002000). A ready-made image is
  [`../../images/usbkm-firmware-4.01.bin`](../../images/).
- Over SWD: program `build/firmware.hex` (application at 0x08002000). Do not erase the
  bootloader pages or the device-ID page at 0x08001C00.

To enter the bootloader from a running application: MASTER_TO_BOOT on the MASTER's bulk
interface 0, the BOOTLOADER command on its XVC interface (`python tools/xvc/xvc_bridge.py --enter-bl
--serial SN`), SLAVE_TO_BOOT_FWD to reach a SLAVE through the MASTER, or the HID feature report
`02 B1 42 4C 00 00 00 00` on a SLAVE's interface 2.

## Verification

```
make check PYTHON=python
```

reads the ELF symbol table, takes every constant descriptor (device, configuration, BOS,
MS OS 2.0 set, HID report descriptors, HID class descriptors, fixed strings) both from the ELF
and from `firmware.bin`, and compares them byte for byte with the hex tables in spec 07 (SLAVE, strings)
and spec 12 (the 4.01 MASTER). It also checks that the vector table passes the bootloader's application
validity rule (SP = 0x20005000, Thumb reset vector inside the image) and that the image fits in 56 KB.

```
make -C tests            # host C compiler needed (gcc / clang)
```

`tests/host_test.c` runs the hardware independent modules on the host: `master_logic.c`
(target selection, rejection, BACK_TO_PC_A, watchdogs, LINK_BEAT, status records, LED rules),
`hid_queue.c` (boot-protocol mouse split, clamping, merging, overflow, ALL_UP) and `serial_no.c`
(serial text and selection). The XVC and JTAG modules are not covered by the host test here; they were
tested on hardware (see the XVC document).

The shared header test in `../../tests/c_proto_test` covers framing, CRC and parser resync.

## Source layout

| File | Content |
|---|---|
| `link.ld` | memory map: flash 0x08002000/56K, RAM 0x20000000/20K, vector table first |
| `include/` | headers of this version (wire protocol, USB IDs, pins, registers, version, flash layout) |
| `src/startup.c` | vector table, reset handler (SCB_VTOR first), fault handlers (reset) |
| `src/mem.c` | freestanding `memcpy`, `memset` |
| `src/clock.c` | PLL 72 MHz from HSE, 48 MHz HSI fallback; 1 ms SysTick counter |
| `src/board.c` | GPIO helpers, LED, PB8 role strap, D+ pulse, BKP handshake (double-tap window, software bootloader entry) |
| `src/uart.c` | USART1..3, 512/256-byte rings, TX pin gating (back-power protection) |
| `src/link.c` | frame send/receive on the UARTs with `include/wire_protocol.h` |
| `src/usb_core.c` | polled USB device engine: EP0 control transfers, standard requests, endpoint/PMA helpers |
| `src/usb_desc.c` | all constant descriptors (golden bytes of specs 07 and 12) |
| `src/serial_no.c` | USB serial string from the UID or the device-ID page |
| `src/master_logic.c` | MASTER decisions: target selection, routing, supervision, status record, LED |
| `src/master.c` | MASTER platform: vendor USB interface, flow control, buttons, XVC hooks, main loop |
| `src/xvc.c`, `xvc.h`, `xvc_core.h` | XVC protocol and the shift engine (hardware independent) |
| `src/xvc_usb.c` | USB side of the XVC function: endpoints 3 and 4 on the `usb_core` engine |
| `src/jtag_io.c`, `jtag_io.h`, `jtag_hal.h` | JTAG engine: TCK mapping, bit-bang and SPI1+DMA paths |
| `src/jtag_hw.c` | JTAG pins, DWT cycle counter, SPI1 and DMA1 at register level |
| `src/hid_queue.c` | SLAVE keyboard / mouse / consumer queues |
| `src/slave.c` | SLAVE: HID composite device, feature commands, link probing, main loop |
| `src/main.c` | common start-up and role selection |
| `scripts/check_descriptors.py` | descriptor check against specs 07 and 12 |
| `tests/` | host unit test |

## Behaviour summary

Common start-up: SCB_VTOR = 0x08002000, clocks, SysTick, LED off, role strap (pull-up, 2 ms,
5 samples, >= 3 low = MASTER), D+ low for 10 ms, then the role loop. BKP_DR2 is cleared once
at 500 ms (closes the bootloader double-tap window). Every fault exception resets at once.

MASTER: host frames on EP 0x01 are parsed byte by byte; reports go to the target SLAVE only
when it is heard; the target is changed by TARGET_SET, the four buttons (PB9 = PC A, PB5, PB14,
PB15 = SLAVE1..3, 20 ms debounce) or BACK_TO_PC_A from the selected SLAVE. A SLAVE's UART TX pin
is driven only while that SLAVE is heard. LINK_BEAT every 100 ms; host silence for 500 ms
releases everything and returns to PC A. A MASTER_REPORT (20-byte frame, alone in its IN
packet) is sent every 100 ms, on every change and on STATUS_POLL. EP1 OUT is re-armed only when
every UART TX ring has at least 128 free bytes.

SLAVE: frames from the MASTER fill the keyboard (16), mouse (16, merging) and consumer (8)
queues, which drain into the three interrupt endpoints. SLAVE_REPORT every 100 ms while
linked, a short probe every 500 ms otherwise (TX pin released after each probe). Link loss for
500 ms releases all keys and buttons. Feature report ID 2 on interface 2 returns
`02, ver lo, ver hi, flags, LEDs, selected, 00, 00` and accepts the bootloader (`02 B1 42 4C`)
and back-to-PC-A (`02 C1 50 41`) commands.

## XVC (JTAG) function

The MASTER's main loop calls `xvc_poll()` in every pass. Without a client the function does nothing:
the four JTAG pins are floating inputs. The PC program `tools/xvc/xvc_bridge.py` enables the pins
(`ENABLE 1`), talks XVC to Vivado on TCP port 2542 and releases the pins when it ends. One `xvc_poll()`
call takes less than 0.5 ms, at most about 1 ms at the slowest TCK, so the 1 ms tasks of the MASTER
(buttons, link watchdogs, status record) keep running while a bitstream is being loaded.

The pins are shared with the SPI LCD header of the carrier board: connect either the LCD or a JTAG
target to J10. In the SLAVE role no XVC code runs and the pins are never touched.

## Known issues

- Windows keeps the driver assignment of a MASTER that it has already seen with 4.00, on some PCs.
  Uninstall the device in the Device Manager and plug it in again if interface 1 does not show up
  (bcdDevice was raised to 0x0110 for this reason).
- `UsbKmHost.exe` logs the USB interface instance ID instead of the board serial number for a
  composite MASTER. Cosmetic.
- Programming the configuration flash through XVC (`.mcs`) was not tested.

Origin and licence of the XVC files: see [`../../PROVENANCE.md`](../../PROVENANCE.md). MIT, like all of this
repository.
