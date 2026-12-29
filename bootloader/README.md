<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 mgsgo -->

# USB-KM bootloader (USB DFU 1.1)

Bootloader for the STM32F103 boards of the USB-KM system. It sits in the first 7 KB of
flash and updates the application over USB DFU. Windows binds WinUSB to it automatically
(BOS + MS OS 2.0 descriptors), so no driver installation is needed. On Linux and macOS,
`dfu-util` works directly.

Behaviour is specified in `docs/spec/01`, `02`, `03` and `07`. Implementation decisions on
points the spec leaves open are listed in `docs/spec/_gaps.md` (section "WP2").

## Flash map

| Range | Content |
|---|---|
| 0x08000000 - 0x08001BFF | this bootloader (7 KB, programmed by SWD only) |
| 0x08001C00 - 0x08001FFF | device-ID page (written once by the bootloader on parts without a valid UID) |
| 0x08002000 - 0x0800FFFF | application (vector table at 0x08002000), written over DFU |

## When the bootloader stays in DFU mode

At reset, still on the 8 MHz HSI clock, it stays in DFU mode if any of these holds:

- the application asked for it (BKP_DR1 = 0x424C, then reset);
- a reset happened inside the application's first ~500 ms (BKP_DR2 = 0xB007, not after power-on).
  That covers a RESET double-tap and a crash loop;
- PB13 is held low;
- there is no valid application at 0x08002000.

Otherwise it writes BKP_DR2 = 0xB007, sets VTOR, and jumps to the application. The application
must clear BKP_DR2 after about 500 ms (spec 02 section 6).

## DFU mode

- USB ID 1209:0001, product `USB-KM Bootloader`. The serial is the 96-bit UID as 24 hex digits,
  or the ID stored in the device-ID page.
- One alternate setting, `Application Flash`. Transfer size is 1024 bytes. The download starts at
  0x08002000, and blocks are placed back to back.
- Each block is erased, programmed and read back before its status stage. The first 8 bytes of
  the image (stack pointer and reset vector) are written last, during the GETSTATUS that follows
  the zero-length DNLOAD. An interrupted download therefore never looks like a valid application.
- After manifestation or DFU_DETACH, the device detaches and resets 200 ms later.
- LED on PC13: slow blink (1 Hz) when idle. Fast blink (10 Hz) while transferring and in dfuERROR.

Flashing an application:

```
dfu-util -d 1209:0001 -D application.bin
```

The project's own DFU flashing tool (spec 10 section 2) works as well.

## Building

Requirements:

- the GNU Arm Embedded toolchain (`arm-none-eabi-gcc`). The build is warning-free with
  GCC 13.3 (STM32CubeIDE) and GCC 14.3 (STM32CubeCLT);
- GNU make with a POSIX shell (Linux/macOS, MSYS2, or the make shipped with STM32CubeCLT on
  Windows);
- Python 3, only for `make check`.

```
make                                          # toolchain from PATH
make TOOLCHAIN=/path/to/gcc-arm/bin/arm-none-eabi-   # tool prefix (directory + "arm-none-eabi-")
make check                                    # compare the descriptors in the image with spec 07
make check PYTHON=python                      # same, where Python 3 is called "python" (Windows)
make clean
```

`TOOLCHAIN` is the full tool prefix, exactly as in `firmware/v400/Makefile`: the directory of the
toolchain binaries followed by `arm-none-eabi-`. Leave it out when `arm-none-eabi-gcc` is on
`PATH`. On Windows the path may use forward slashes, for example
`TOOLCHAIN=C:/toolchain/bin/arm-none-eabi-`.

Outputs, in `build/`:

- `bootloader.elf`, `bootloader.bin`, `bootloader.hex`;
- `bootloader.map`.

The build is freestanding: `-nostdlib`, no libc, no libgcc, and no memcpy/memset of its own. It uses `-Wall -Wextra` and must
compile without warnings. The linker fails the build if the image reaches the device-ID page.

`scripts/check_descriptors.py` reads the golden descriptor bytes from
`docs/spec/07-hid-and-descriptors.md`, finds each descriptor table in the ELF symbol table, and
compares the bytes in `bootloader.bin` with the spec. It covers device, configuration, BOS,
MS OS 2.0 set, and strings 0, 1, 2 and 4. It also checks the image size and the first two vector
words. It uses only the Python standard library.

## Programming the bootloader

Program `build/bootloader.hex`, or `build/bootloader.bin` at 0x08000000, with any SWD tool, such
as STM32CubeProgrammer, OpenOCD, pyOCD or J-Link. **Erase only the pages the image covers.**
Do not use a full-chip or mass erase, unless you want to remove the device-ID page. On parts
without a factory UID, that changes the board's serial number.

Example with OpenOCD and an ST-Link:

```
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg \
        -c "program build/bootloader.bin 0x08000000 verify reset exit"
```

(`program` erases only the sectors the file covers.)

## Source layout

| File | Content |
|---|---|
| `src/startup.c` | vector table, reset handler (.data/.bss init), fault → reset |
| `src/main.c` | boot decision call, DFU-mode start-up order, polled main loop, LED, delayed reset |
| `src/boot.c` | backup-register markers, PB13 button, application validity test, jump |
| `src/hw.c` | PLL clock set-up (HSE 72 MHz / HSI 48 MHz fallback), SysTick tick, LED, D+ pulse |
| `src/flash.c` | unlock/lock, page erase, halfword program with read-back |
| `src/serial.c` | UID / device-ID page / one-time ID generation |
| `src/desc.c` | constant descriptor tables (UTF-16 literals) and the run-time serial string |
| `src/usbd.c` | polled USB device core, EP0 control transfers, standard and MS OS 2.0 vendor requests |
| `src/dfu.c` | DFU 1.1 state machine, download/upload, manifestation |
| `link.ld` | memory layout and size/RAM-window assertions |
