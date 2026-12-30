# Hardware

Carrier board for four Blue Pill modules (one MASTER and three SLAVE), a 0.96" I2C OLED and a 2.0"
SPI LCD. Each revision is a folder here.

| Folder | Revision | Status |
|---|---|---|
| [`02-4board-th-hole-A01/`](02-4board-th-hole-A01/) | **A01**, through-hole headers; **needs the PA6 jumper** (see its README), then identical to A02. Not distributed | ordered 2026-12-12 |
| [`04-4board-th-hole-A02/`](04-4board-th-hole-A02/) | **A02**: A01 with J10 pin 5 on PA6 (MISO / TDO) built in, JTAG silk, GND thermal relief. **The revision to build** | design files |

Later revisions and the SMD socket variant will be added as further folders.

**No PCB?** [`HAND-WIRING.md`](HAND-WIRING.md) explains how to build the system from plain Blue Pill
modules, wires and four buttons, with figures that show which pin goes where.

## Licence

The hardware design files in this folder (EasyEDA project, schematic, PCB layout, Gerber, BOM,
pick-and-place, drawings) are licensed under the **MIT License**, see [`LICENSE`](LICENSE) (the same
text as the repository's top-level licence), Copyright (c) 2026 mgsgo.

Component symbols and footprints come from the EasyEDA / LCSC component library (the LCSC part numbers
are in the BOM). Their terms are those of that library; the MIT grant covers the design itself:
schematic, placement, routing, board outline, silkscreen text and the documents.
