<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 mgsgo -->

# USB-KM application firmware 4.02 (MASTER / SLAVE, MASTER with XVC JTAG and display test)

Firmware 4.02 is [4.01](../v401/) plus a **test of the two displays of the carrier board**: the 0.96" I2C
OLED (SSD1306, connector J9) and the 2.0" SPI LCD (ST7789V, connector J10). When the MASTER starts it
draws a test picture on both. The picture is the only display function of this version: there is no
command from the PC yet and nothing is shown while the program runs. Everything else (keyboard and mouse
sharing, the XVC JTAG adapter, the SLAVE role) is unchanged.

One firmware image for every USB-KM board (STM32F103C8 "Blue Pill" class). A strap on
**PB8** selects the role once at power-up:

| PB8 at power-up | Role | USB device |
|---|---|---|
| tied to GND | MASTER | composite, VID:PID 1209:0002, `USB-KM Master`: interface 0 = vendor bulk link to the PC program, interface 1 = XVC JTAG (bulk 0x03 OUT / 0x84 IN) |
| open | SLAVE | HID composite keyboard + mouse + consumer/vendor feature, 1209:0003, `USB-KM Slave` |

The image runs behind the DFU bootloader (`../../bootloader`, the 4.00 bootloader is used unchanged) and
is linked at **0x08002000** (56 KB flash, 20 KB RAM). Firmware version word: **0x0402** ("4.02",
`include/version.h`). This folder is self-contained: it has its own copy of the headers in `include/`.

The USB descriptors are those of 4.01 ([`../../docs/spec/12-v401-master-descriptors.md`](../../docs/spec/12-v401-master-descriptors.md)) plus the
interface names of 4.02 ([`../../docs/spec/13-v402-master-interface-names.md`](../../docs/spec/13-v402-master-interface-names.md)),
the XVC function is described in [`../../docs/xvc.md`](../../docs/xvc.md).

## Differences from 4.01

| | 4.01 | 4.02 |
|---|---|---|
| Display | none | test picture on the OLED and the LCD at MASTER start-up (about 1 s, before USB starts) |
| MASTER interface names | none (both Windows entries are called `USB-KM Master`) | interface 0 `USB-KM Master (KM link)`, interface 1 `USB-KM Master (XVC JTAG)` (`iInterface` strings 4 and 5), bcdDevice 0x0120 |
| New files | | `src/display.c`, `src/display.h` |
| Changed files | | `master.c` (display call, two string cases), `xvc.c` (gives the LCD pins back on `ENABLE 1`, reports the display status), `usb_desc.c/.h` (interface names), `include/usb_ids.h`, `version.h` |
| XVC `INFO` reply | byte 13 = 0 | byte 13 = display status (see below) |
| Image size | text about 12.4 KB, bss about 7.4 KB | text about 14.7 KB, bss about 8.4 KB |
| USB descriptors, SLAVE, bootloader, wire protocol | | unchanged |

## Interface names

The MASTER is a composite device, and Windows lists one entry per interface. With 4.02 each interface has its own
name (`iInterface` string), so the Device Manager and the registry show `USB-KM Master (KM link)` and
`USB-KM Master (XVC JTAG)` as the bus-reported device description. bcdDevice is 0x0120. A Windows PC that has
already installed the MASTER keeps the old display name `USB-KM Master` for the existing entries (the name is stored when the device is first installed); uninstall the two interface entries
in the Device Manager (administrator) and plug the board in again to get the new names. The check of the
descriptors is in spec 13.

## The displays

| Display | Connector | Pins | Controller |
|---|---|---|---|
| OLED 0.96", 128 x 64 | J9 | PB6 SCL, PB7 SDA (I2C1, 400 kHz, address 0x3C, then 0x3D) | SSD1306 |
| LCD 2.0", 240 x 320 | J10 | PA5 SCK, PA7 MOSI, PA4 CS (held low), PB0 DC; J10 pin 5 (RST, PA6) not driven | ST7789V, write only |

These are the pins of the **A02** carrier board. **An A01 board must have the PA6 jumper** (J10 pin 5 to PA6, see
[`../../hardware/02-4board-th-hole-A01/`](../../hardware/02-4board-th-hole-A01/)): all firmware of this repository, including the
XVC function of 4.01, assumes that J10 pin 5 is PA6 (TDO of the JTAG port, which is also the LCD's RST pin).
PB1 is never driven; on A01 it stays a floating input.

**Orientation.** The pictures are drawn the way the modules sit on the carrier board: the OLED as a
64 x 128 portrait picture (270 degrees clockwise against the default scan direction of the module, done in
software), the LCD as a 320 x 240 landscape picture (`MADCTL 0xA0`). In both pictures the big letter `F` is
upright and not mirrored, and the four corners of the LCD are red (top left), green (top right),
blue (bottom left) and white (bottom right). If you mount a module differently, change the coordinate
mapping in `oled_rect()` and `LCD_MADCTL` in `src/display.c`.

**LCD start-up.** No hardware reset pulse: the RST pin of the LCD (J10 pin 5, PA6) is left alone and the module is reset
by the SWRESET command. A hardware reset pulse (high 5 ms, low 20 ms, high 150 ms, built in with
`-DLCD_DRIVE_RST=1`) did not give a picture on the tested module and board, while the SWRESET-only start-up did;
the cause was not found. After a 150 ms wait the sequence is SWRESET, SLPOUT, COLMOD 0x55
(RGB565), MADCTL, INVON, NORON, DISPON. These commands are sent with SCK and MOSI as plain GPIO pins (slowly, tens of kHz), because this module ignored them when they were sent by the SPI hardware. Afterwards the two pins
go to SPI1 (mode 0, MSB first, 18 MHz) and the pixels are sent by polling.

**Sharing with XVC.** The LCD pins PA4..PA7 are the JTAG pins (PA6 is TDO of the JTAG port and the RST pin of the LCD):
**connect either the LCD or a JTAG target to J10, never both.** When the PC program
turns the JTAG pins on (`ENABLE 1`) the firmware first floats PA4..PA7 and PB0 and resets SPI1; the
picture stays on the LCD. After that the LCD is not drawn again until the next reset.

**Status.** The `INFO` reply of the XVC interface carries a status byte at offset 13:

| Bit | Meaning |
|---|---|
| 0x01 | the OLED answered on the I2C bus |
| 0x02 | ... at address 0x3D instead of 0x3C |
| 0x04 | the LCD sequence and the test picture were sent (the LCD cannot be read back) |
| 0x80 | the pins were given back to XVC |

On a board with both displays after a reset the byte is 0x05. Without an OLED it is 0x04: the LCD bit is set
whether or not a module is plugged in. The LCD pins are driven for about 1 s after every reset, so do not leave a
JTAG target (or anything else) on J10 during a reset.

## Building

Requirements: an `arm-none-eabi` GCC (tested with GCC 13.3 from STM32CubeIDE) and GNU make with
a POSIX shell, `mkdir` and `rm` on `PATH`. On Windows the make bundled with STM32CubeIDE has
all of these in its `tools/bin` folder.

```
make                                   # toolchain from PATH (arm-none-eabi-gcc ...)
make TOOLCHAIN=/path/to/bin/arm-none-eabi-
make check PYTHON=python               # descriptor check (needs Python 3)
make clean
```

`TOOLCHAIN` is the full tool prefix, exactly as in `bootloader/Makefile`. Outputs in `build/`:
`firmware.bin` (raw image for the DFU bootloader, offset 0 = 0x08002000), `firmware.hex` (Intel HEX for
SWD programming), `firmware.elf` and `firmware.map`.

The build uses `-Wall -Wextra` (plus `-Wshadow -Wstrict-prototypes -Wmissing-prototypes`) and
is expected to produce no warnings. It links with `-nostdlib` and without libgcc.
Typical size (GCC 13.3, `-Os`): text about 14.7 KB, data 36 bytes, bss about 8.4 KB (4 KB shift vectors of
the XVC function, 1 KB OLED picture).

## Flashing

- Over USB with the bootloader: `dfu-util -d 1209:0001 -D build/firmware.bin`, or any DFU 1.1 tool
  (VID:PID 1209:0001, transfer size 1024, application base 0x08002000). A ready-made image is
  [`../../images/usbkm-firmware-4.02.bin`](../../images/).
- Over SWD: program `build/firmware.hex`. Do not erase the bootloader pages or the device-ID page at 0x08001C00.

To enter the bootloader from a running application see the 4.01 README (`MASTER_TO_BOOT`, the XVC
`--enter-bl`, `SLAVE_TO_BOOT_FWD`, or the HID feature report on a SLAVE).

## Verification

`make check PYTHON=python` compares every constant USB descriptor in the image with the hex tables of specs
07, 12 and 13 and checks the vector table and the image size (20 checks). `make -C tests` runs the host unit test
of `master_logic.c`, `hid_queue.c` and `serial_no.c` (needs a host C compiler). The display code has no host
test; it was run on a board (OLED and LCD, MASTER, A01 carrier with the PA6 jumper): the OLED answered, and the orientation of both
pictures was checked by eye. The LCD cannot be read back, so the check there is the picture itself.

## Source layout

As in [4.01](../v401/README.md#source-layout), plus:

| File | Content |
|---|---|
| `src/display.c`, `display.h` | OLED test picture (SSD1306 over polling I2C1), LCD test picture (ST7789V over SPI1), 5x7 font of the characters the test needs, pin hand-back for XVC |

## Known issues

- Only a test picture: no text, no command from the PC, no redraw. The displays are drawn once at start-up.
- The LCD and the JTAG cable cannot be connected to J10 at the same time (see above). After JTAG use, reset
  the board to see the test picture again.
- If an LCD module is missing or wired differently, nothing happens (no error): the LCD cannot be read.
- Tested on an A01 board with the PA6 jumper, which is electrically the same as A02; not on an A02 board itself.
- Windows keeps the driver assignment of a MASTER that it has already seen with 4.00, on some PCs. Uninstall
  the device in the Device Manager and plug it in again if interface 1 does not show up.
- `UsbKmHost.exe` logs the USB interface instance ID instead of the board serial number for a composite MASTER.
  Cosmetic.
- Programming the configuration flash through XVC (`.mcs`) was not tested.

Origin and licence: see [`../../PROVENANCE.md`](../../PROVENANCE.md). MIT, like all of this repository.
