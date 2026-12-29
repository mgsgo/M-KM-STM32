# Carrier board 04-4board-th-hole-A02 (REVISION A02)

The same carrier board as [A01](../02-4board-th-hole-A01/): four Blue Pill modules (MASTER, SLAVE1..3) in
20-pin through-hole sockets, four target push buttons, a 4-pin I2C OLED header (J9), a 7-pin SPI LCD
header (J10) and a spare IO header (J11, not populated). Two layers, GND copper pour, outline
110.49 x 73.66 mm. Schematic page name: `M-KM-STM32`. Licence: MIT (see `../LICENSE`).

| Folder | Contents |
|---|---|
| `design/` | `M-KM-STM32_A02.epro`: EasyEDA Pro project (schematic + PCB), import it with *File -> Open* |
| `manufacturing/` | `Gerber_M-KM-STM32_A02.zip`, `BOM_M-KM-STM32_A02.xlsx`, `PickAndPlace_M-KM-STM32_A02.xlsx` |
| `docs/` | `M-KM-STM32_A02_schematic.pdf` (schematic) and the 3D views |

## 3D views

Rendered by the EasyEDA 3D preview.

![3D view, angled](docs/3d-angled.png)

| Top | Bottom |
|---|---|
| ![3D view, top](docs/3d-top.png) | ![3D view, bottom](docs/3d-bottom.png) |

## What changed from A01

1. **J10 pin 5 is connected to the MASTER pin PA6** (SPI1 MISO, net `SPI_MISO`) instead of PB1. PB1 is
   left unconnected on this revision. PA6 can be an input (MISO, or TDO of a JTAG port) or a GPIO output.
   A01 needed a jumper wire for this, see `../02-4board-th-hole-A01/docs/RST-PA6-jumper.png`.
2. **Silkscreen.** `REVISION:A02`. The port-name row next to J10 shows `PA6` for pin 5. A second column
   of JTAG names is printed next to J10: `GND` (1), `3.3V` (2), `TCK` (3, PA5), `TDI` (4, PA7),
   `TDO` (5, PA6) and `TMS` (7, PA4). The port-name rows of J9 and J10 also name pin 1 (`GND`) and pin 2
   (`3.3V`). The LCD function names (`SCK`, `SDA`, `RST`, `DC`, `CS`) are unchanged: they are the pin
   names of the LCD module.
3. **GND thermal relief.** The GND pads of the through-hole parts connect to the copper pour with four
   spokes (45 degrees, 10 mil wide, 10 mil gap) instead of a solid connection, so soldering a GND pin is
   easier. Vias stay solid.

J10 as a JTAG port (pin 1 GND, 3 TCK, 4 TDI, 5 TDO, 7 TMS) is 3.3 V only; the firmware side is described in
[`../../docs/xvc.md`](../../docs/xvc.md). Do not plug an LCD and a
JTAG target into J10 at the same time: they share the pins.

## Design checks

The EasyEDA design rule check passed on 2026-12-29 (no errors). The Gerber, BOM, pick-and-place and
schematic files were exported on the same day from the project in `design/`.
