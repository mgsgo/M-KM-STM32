<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 mgsgo -->

# USB-KM application firmware (MASTER / SLAVE)

One firmware image for every USB-KM board (STM32F103C8 "Blue Pill" class). A strap on
**PB8** selects the role once at power-up:

| PB8 at power-up | Role | USB device |
|---|---|---|
| tied to GND | MASTER | vendor bulk interface for WinUSB, VID:PID 1209:0002, `USB-KM Master` |
| open | SLAVE | HID composite keyboard + mouse + consumer/vendor feature, 1209:0003, `USB-KM Slave` |

The image runs behind the DFU bootloader (`../../bootloader`) and is linked at **0x08002000**
(56 KB flash, 20 KB RAM). Firmware version word: **0x0400** ("4.00", `../../include/version.h`).

The behaviour follows `../../docs/spec` (01, 02, 04, 05, 06, 07, 10). Implementation choices where
the spec is silent are listed in `../../docs/spec/_gaps.md` (section WP3).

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
`memset` are provided in `src/mem.c` in case the compiler emits calls to them.

Typical size (GCC 13.3, `-Os`): text about 9.2 KB, data 36 bytes, bss about 3.2 KB.

## Flashing (reference only)

- Over USB with the bootloader: `dfu-util -d 1209:0001 -D build/firmware.bin`, or the project's
  DFU flashing tool through make:
  `make dfu DFU_TOOL=<path to the tool> SERIAL=<SN>` (also `dfu-master MASTER_SERIAL=<SN>`,
  `dfu-slave SLAVE_SERIAL=<SN>`). The tool path and serials are always given on the command
  line.
- Over SWD: program `build/firmware.hex` (application at 0x08002000). Do not erase the
  bootloader pages or the device-ID page at 0x08001C00.

To enter the bootloader from a running application: MASTER_TO_BOOT on the MASTER's bulk
interface, SLAVE_TO_BOOT_FWD to reach a SLAVE through the MASTER, or the HID feature report
`02 B1 42 4C 00 00 00 00` on a SLAVE's interface 2.

## Verification

```
python -I scripts/check_descriptors.py --elf build/firmware.elf --bin build/firmware.bin \
       --spec ../../docs/spec/07-hid-and-descriptors.md
```

Reads the ELF symbol table, takes every constant descriptor (device, configuration, BOS,
MS OS 2.0 set, HID report descriptors, HID class descriptors, fixed strings) both from the ELF
and from `firmware.bin`, and compares them byte for byte with the hex tables in spec 07. It also
checks that the vector table passes the bootloader's application validity rule
(SP = 0x20005000, Thumb reset vector inside the image) and that the image fits in 56 KB.

```
make -C tests            # host C compiler needed (gcc / clang)
```

`tests/host_test.c` runs the hardware independent modules on the host:

- `master_logic.c`: the five status-record samples of spec 11 section 3 (built with version
  0x0301 as in the spec), target selection and rejection, BACK_TO_PC_A, watchdogs, LINK_BEAT,
  SLAVE_TO_BOOT_FWD, bootloader scheduling across counter wrap, LED rules;
- `hid_queue.c`: the boot-protocol mouse split of spec 11 section 7, report-protocol clamping,
  merging, queue overflow rules, ALL_UP;
- `serial_no.c`: serial text and selection (UID / device-ID page / zeros, spec 11 section 6 and
  the example string in spec 07).

The shared header test in `../../tests/c_proto_test` covers framing, CRC and parser resync.

## Source layout

| File | Content |
|---|---|
| `link.ld` | memory map: flash 0x08002000/56K, RAM 0x20000000/20K, vector table first |
| `src/startup.c` | vector table, reset handler (SCB_VTOR first), fault handlers (reset) |
| `src/mem.c` | freestanding `memcpy`, `memset` |
| `src/clock.c` | PLL 72 MHz from HSE, 48 MHz HSI fallback; 1 ms SysTick counter |
| `src/board.c` | GPIO helpers, LED, PB8 role strap, D+ pulse, BKP handshake (double-tap window, software bootloader entry) |
| `src/uart.c` | USART1..3, 512/256-byte rings, TX pin gating (back-power protection) |
| `src/link.c` | frame send/receive on the UARTs with `include/wire_protocol.h` |
| `src/usb_core.c` | polled USB device engine: EP0 control transfers, standard requests, endpoint/PMA helpers |
| `src/usb_desc.c` | all constant descriptors (golden bytes of spec 07) |
| `src/serial_no.c` | USB serial string from the UID or the device-ID page |
| `src/master_logic.c` | MASTER decisions: target selection, routing, supervision, status record, LED |
| `src/master.c` | MASTER platform: vendor USB interface, flow control, buttons, main loop |
| `src/hid_queue.c` | SLAVE keyboard / mouse / consumer queues |
| `src/slave.c` | SLAVE: HID composite device, feature commands, link probing, main loop |
| `src/main.c` | common start-up and role selection |
| `scripts/check_descriptors.py` | descriptor check against spec 07 |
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
