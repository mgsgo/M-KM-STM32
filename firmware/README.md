# Firmware

One folder per firmware version. Every folder builds on its own (`make -C firmware/<version>`) and
uses the shared headers in [`../include`](../include) and the bootloader in [`../bootloader`](../bootloader).

| Folder | Version | Contents |
|---|---|---|
| [`v400/`](v400/) | 4.00 | MASTER and SLAVE application (role chosen by the PB8 strap), USB keyboard/mouse sharing |
| [`v401/`](v401/) | 4.01 | 4.00 plus the XVC JTAG function of the MASTER (composite USB device); has its own copy of the headers |
| [`v402/`](v402/) | 4.02 | 4.01 plus a test picture on the OLED (SSD1306, I2C) and the LCD (ST7789V, SPI) of the carrier board at MASTER start-up; own copy of the headers |

Built binaries of each version are in [`../images`](../images). Block diagrams: [4.00](../README.md#firmware-v400-block-diagram),
[4.01](../README.md#firmware-v401-block-diagram-with-xvc) (4.02 has the same layers plus the display module). The PC tools for 4.01 and 4.02 are in [`../tools/xvc`](../tools/xvc).

Licence: MIT, see [`../LICENSE`](../LICENSE).
