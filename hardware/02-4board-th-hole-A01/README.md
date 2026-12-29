# Carrier board 02-4board-th-hole-A01 (REVISION A01)

Four Blue Pill modules (MASTER, SLAVE1..3) in 20-pin through-hole sockets, tact switches to choose the
target, a 4-pin I2C OLED header (J9), a 7-pin SPI LCD header (J10) and a spare IO header (J11, not
populated). Board outline 110.49 x 73.66 mm, two layers, GND copper pour. Schematic page name:
`M-KM-STM32`. Licence: MIT (see `../LICENSE`).

| Folder | Contents |
|---|---|
| `design/` | `M-KM-STM32_A01.epro`: EasyEDA Pro project (schematic + PCB), import it with *File -> Open* |
| `manufacturing/` | `Gerber_M-KM-STM32_A01.zip`, `BOM_M-KM-STM32_A01.xlsx`, `PickAndPlace_M-KM-STM32_A01.xlsx` |
| `docs/` | `M-KM-STM32_A01_schematic.pdf` (schematic), `RST-PA6-jumper.png`, 3D views |

The Gerber zip was exported again on 2026-12-29 from the same project, after the schematic page was
renamed. A layer-by-layer comparison with the export of 2026-12-11 (the one kept in the project's order
folder) shows the same drawn objects and the same copper area; only the coordinates of one vertex on a
straight copper edge are written differently.

## 3D views

Rendered by the EasyEDA 3D preview.

![3D view, angled](docs/3d-angled.png)

| Top | Bottom |
|---|---|
| ![3D view, top](docs/3d-top.png) | ![3D view, bottom](docs/3d-bottom.png) |

## Known limitation of this revision

J10 pin 5 (named `LCD_RST` in the schematic) is wired to PB1. The MASTER's SPI MISO pin is PA6, which is
not routed to J10. To use J10 as a JTAG/XVC port (TDO = PA6, firmware 4.01, see [`../../docs/xvc.md`](../../docs/xvc.md)) wire PA6 to J10 pin 5 with a
jumper, as drawn in [`docs/RST-PA6-jumper.png`](docs/RST-PA6-jumper.png) (bottom view). Leave PB1 as a
floating input then, and do not plug the LCD in at the same time. Soldering GND of the sockets is hard on
this revision because the GND pins connect to the pour directly (no thermal relief).

## Pin use of the MASTER

| Function | Pins |
|---|---|
| SLAVE UART links | PA9/PA10 (SLAVE1), PA2/PA3 (SLAVE2), PB10/PB11 (SLAVE3) |
| Target buttons | PB9 (PC A), PB5 (SLAVE1), PB14 (SLAVE2), PB15 (SLAVE3) |
| I2C OLED | PB6 (SCL), PB7 (SDA) |
| SPI LCD (J10) | PA5 SCK, PA7 MOSI, PA4 CS, PB0 DC, PB1 RST |
| Free IO (J11) | PA0, PA1, PC14, PA8, PB12 |
