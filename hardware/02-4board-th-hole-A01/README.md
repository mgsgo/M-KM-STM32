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

## Required modification: jumper from PA6 to J10 pin 5

**Every A01 board needs this jumper wire before it is used with the firmware of this repository.** With it,
A01 is electrically the same as [A02](../04-4board-th-hole-A02/), and the firmware (the XVC JTAG function of 4.01
and the LCD of 4.02) is written for that pin map.

On the A01 board J10 pin 5 (named `LCD_RST` in the schematic) is wired to PB1, and the MASTER's SPI MISO pin PA6 is
not routed to J10. Wire **PA6 to J10 pin 5** with a jumper wire, as drawn in the picture (bottom view of the board), and
leave PB1 unconnected: the firmware never drives it.

![PA6 to J10 pin 5 jumper](docs/RST-PA6-jumper.png)

J10 pin 5 is then TDO (input) when a JTAG target is connected; with the LCD plugged in it is the LCD's RST pin, which
firmware 4.02 leaves alone (the LCD is reset by its SWRESET command) ([`../../docs/xvc.md`](../../docs/xvc.md)); use one of them, never both at the same time. A01 is not
distributed as a product; its files are kept as the first batch of the design. Use [A02](../04-4board-th-hole-A02/)
for a new build. Soldering GND of the sockets is hard on this revision because the GND pins connect to the pour
directly (no thermal relief).

## Pin use of the MASTER

| Function | Pins |
|---|---|
| SLAVE UART links | PA9/PA10 (SLAVE1), PA2/PA3 (SLAVE2), PB10/PB11 (SLAVE3) |
| Target buttons | PB9 (PC A), PB5 (SLAVE1), PB14 (SLAVE2), PB15 (SLAVE3) |
| I2C OLED | PB6 (SCL), PB7 (SDA) |
| SPI LCD (J10) | PA5 SCK, PA7 MOSI, PA4 CS, PB0 DC; J10 pin 5 (RST) is PA6 **with the jumper** (the board itself wires it to PB1), not driven by 4.02 |
| Free IO (J11) | PA0, PA1, PC14, PA8, PB12 |
