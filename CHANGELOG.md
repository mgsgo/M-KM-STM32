# Changelog

Versions of the application firmware (`firmware/`), with the matching images in [`images/`](images/README.md).
The bootloader stays at 4.00 for all of them.

## 4.02

Display test, names for the two MASTER interfaces, and a fix in the XVC PC program.

- **Display test** at MASTER start-up (about 1 s, before USB starts): a test picture on the carrier board's
  0.96" OLED (SSD1306, I2C1 on PB6/PB7) and 2.0" LCD (ST7789V on SPI1, PA4/PA5/PA7, DC on PB0). The OLED is drawn as
  64 x 128 portrait, the LCD as 320 x 240 landscape, in the orientation of the modules on the carrier board. The LCD's
  RST pin (J10 pin 5, PA6) is not driven; the module is reset by its SWRESET command. See
  [`firmware/v402/README.md`](firmware/v402/README.md).
- **XVC and the LCD share J10.** The firmware gives PA4..PA7 back when the PC program enables JTAG; the picture stays on
  the LCD. The XVC `INFO` reply reports a display status byte (offset 13).
- **Interface names.** The two interfaces of the MASTER now have their own names, `USB-KM Master (KM link)` and
  `USB-KM Master (XVC JTAG)`, so that Windows lists them as different devices. bcdDevice is 0x0120. New spec
  [13](docs/spec/13-v402-master-interface-names.md); `make check` compares the image with specs 07, 12 and 13 (20 checks).
  A PC that has already installed the MASTER keeps the old display name until the two interface entries are uninstalled in the
  Device Manager and the board is plugged in again.
- **Carrier board A01 needs the PA6 jumper** (J10 pin 5 to PA6) for all firmware of this repository; A02 has it on the
  board. See [`hardware/02-4board-th-hole-A01/`](hardware/02-4board-th-hole-A01/).
- **`tools/xvc/xvc_bridge.py`:** the reply delay for the chip scan of the Vivado hardware server used to end after a fixed 5 s,
  in the middle of the scan, and the first connection failed now and then with "No devices detected". It now lasts until the scan has
  ended. The log is written line by line.

Updating: write `images/usbkm-firmware-4.02.bin` to a board that already has the bootloader (USB DFU, `1209:0001`), as for
every version. SLAVE boards do not need it; MASTER and SLAVE of 4.01 and 4.02 work together.

Tested: MASTER (A01 carrier with the PA6 jumper, OLED and LCD plugged in) and SLAVE; keyboard/mouse sharing; Vivado 2025.2.1
programming an XC7K325T through the MASTER; the displays checked by eye. Not tested: A02 board, Linux/macOS for the XVC PC
program, a JTAG target and the LCD plugged in at the same time (not allowed: they share J10).

## 4.01

The MASTER is also a JTAG adapter for the Xilinx Virtual Cable (XVC) protocol (second USB interface, `tools/xvc/xvc_bridge.py`
for Vivado). Composite USB device, bcdDevice 0x0110. See [`firmware/v401/README.md`](firmware/v401/README.md) and
[`docs/xvc.md`](docs/xvc.md).

## 4.00

First version of this repository: USB DFU bootloader and one application image for MASTER and SLAVE (role chosen by the PB8
strap), keyboard and mouse sharing over UART links, host programs for Windows and Linux. See
[`firmware/v400/README.md`](firmware/v400/README.md).
