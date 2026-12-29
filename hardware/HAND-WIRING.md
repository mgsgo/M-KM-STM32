# Hand-wiring guide: build USB-KM without the carrier board

You do not need the PCB. A working USB-KM is two to four ready-made **Blue Pill** modules
(STM32F103C8), a handful of wires and four push buttons. This guide shows what to connect where.
It matches firmware **4.00** (`../firmware/v400`) and **4.01** (`../firmware/v401`); ready-made binaries are in `../images`.

| Figure | Shows |
|---|---|
| [`wiring-overview.svg`](hand-wiring/wiring-overview.svg) | how the boards are joined |
| [`master-pins.svg`](hand-wiring/master-pins.svg) | every pin to wire on the MASTER |
| [`slave-pins.svg`](hand-wiring/slave-pins.svg) | the three wires of a SLAVE |
| [`swd-programming.svg`](hand-wiring/swd-programming.svg) | ST-LINK connection for the first programming |
| [`jtag-pins.svg`](hand-wiring/jtag-pins.svg) | optional: the JTAG wires of the MASTER (firmware 4.01) |

## 1. What you build

![Wiring overview](hand-wiring/wiring-overview.svg)

- One **MASTER** board is plugged into PC A, the PC that has the physical keyboard and mouse.
- Up to three **SLAVE** boards, each plugged into one controlled PC (PC B, C, D).
- The boards are joined only by **UART wires** (TX to RX, RX to TX) and a common **GND**.
- Every board runs the same firmware. A single wire from **PB8 to GND** makes a board the MASTER.

Smallest useful system: one MASTER and one SLAVE (two Blue Pills).

## 2. Parts and tools

| Part | Qty | Notes |
|---|---|---|
| Blue Pill module, STM32F103C8 | 2 to 4 | The usual 2 x 20 pin module with an 8 MHz crystal and a USB connector. Clone chips work. |
| USB cable | 1 per board | Must be a **data** cable, not charge-only. |
| Push button, normally open | 4 | For the MASTER only. Any size, e.g. 6 mm tact switches. |
| Hook-up wire | about 25 | Several colours help: TX, RX, GND. |
| Pin headers | as needed | Solder them to the modules, or solder wires directly. |
| ST-LINK V2 (or another SWD programmer) | 1 | Only for the **first** programming of each board. |
| STM32CubeProgrammer | | Writes the two binaries with the ST-LINK. |
| Perfboard (optional) | | To mount everything permanently. |
| Multimeter (optional) | | To check wires and the USB pull-up. |

## 3. Rules that prevent damage

- The boards run at **3.3 V**. Wire only the pins named in the figures. Never connect a 5 V pin to a signal pin.
- **No power wire between boards.** Each board gets its power from the USB cable of its own PC.
- All boards share one **GND**.
- UART wires cross: **TX goes to RX** and RX goes to TX. Keep them short.
- While programming with an ST-LINK, power the board either from the ST-LINK 3.3 V pin or from USB, never both.

## 4. Step 1: prepare the modules

1. Solder the pin headers (or your wires) to every module.
2. Mark the boards with a pen: MASTER, SLAVE1, SLAVE2, SLAVE3. They are identical until PB8 is wired.
3. The firmware expects the usual fixed 1.5 kΩ pull-up on USB D+ (PA12). On some cheap boards that resistor has a wrong value. If a PC does not detect a board at all, measure it.

## 5. Step 2: first programming with the ST-LINK

A new Blue Pill has no bootloader. Write the bootloader and the application once through SWD.
Every board gets the same two files: the bootloader and one application file. Use 4.00, or 4.01 if you want the
JTAG function (section 11); use the same version on all boards.

![SWD programming](hand-wiring/swd-programming.svg)

Connect four wires: 3.3 V, SWDIO, SWCLK and GND. With the USB connector at the top, the header at the
bottom edge usually reads **3V3, DIO, CLK, GND** from left to right; check the names printed on your board.
Leave the USB cable unplugged. Then, from the repository root:

    STM32_Programmer_CLI -c port=SWD mode=UR -d images/usbkm-bootloader-4.00.bin 0x08000000 -v
    STM32_Programmer_CLI -c port=SWD mode=UR -d images/usbkm-firmware-4.00.bin 0x08002000 -v -rst

(for 4.01 use `images/usbkm-firmware-4.01.bin`).

- Do **not** run a full chip erase on a board that has already been used. The page at `0x08001C00`
  holds the serial number that the bootloader generated; erasing it gives the board a new serial.
- After this, the application can be updated over USB (DFU, VID:PID `1209:0001`) without the ST-LINK.
  See `../images/README.md` and `../README.md`.

## 6. Step 3: wire the MASTER

![MASTER pins](hand-wiring/master-pins.svg)

The MASTER needs a strap wire, four buttons and three UART channels. Wire list:

| # | From | To | Purpose |
|---|---|---|---|
| 1 | PB8 | GND | Role strap: this board is the MASTER |
| 2 | PB9 | button, other side to GND | button **PC A** |
| 3 | PB5 | button, other side to GND | button **SLAVE1** |
| 4 | PB14 | button, other side to GND | button **SLAVE2** |
| 5 | PB15 | button, other side to GND | button **SLAVE3** |

No resistors are needed: the firmware uses the internal pull-ups. The UART wires to the SLAVEs are in
step 5. PB13 with a button to GND is an optional bootloader button.

## 7. Step 4: wire each SLAVE

![SLAVE pins](hand-wiring/slave-pins.svg)

A SLAVE has only three wires, all to the MASTER (step 5). **Leave PB8 open.** The role is read once at
power-up: PB8 open = SLAVE.

## 8. Step 5: join the boards

Use the overview figure in section 1 and this table. The SLAVE side is always the same pair of pins.

| Link | MASTER TX | MASTER RX | SLAVE TX | SLAVE RX | GND |
|---|---|---|---|---|---|
| SLAVE1 (channel 1) | PA9 to SLAVE RX | PA10 from SLAVE TX | PA9 | PA10 | MASTER GND to SLAVE GND |
| SLAVE2 (channel 2) | PA2 to SLAVE RX | PA3 from SLAVE TX | PA9 | PA10 | MASTER GND to SLAVE GND |
| SLAVE3 (channel 3) | PB10 to SLAVE RX | PB11 from SLAVE TX | PA9 | PA10 | MASTER GND to SLAVE GND |

That is, for SLAVE1: MASTER PA9 to SLAVE PA10, MASTER PA10 to SLAVE PA9, and GND to GND. Leave the
channels of missing SLAVEs unconnected.

## 9. Step 6: connect, run the PC program, test

1. Plug the **MASTER** into PC A. Windows shows **USB-KM Master** (`1209:0002`) and binds WinUSB by
   itself; no driver installation is needed.
2. Build and start `UsbKmHost.exe` on PC A (see `../README.md`, section Building).
3. Plug each **SLAVE** into its PC. The PC sees an ordinary USB keyboard and mouse (**USB-KM Slave**,
   `1209:0003`).
4. Watch the LED (PC13) of each board:

| Board | LED | Meaning |
|---|---|---|
| MASTER | blinks once per second | no SLAVE heard yet |
| MASTER | off | target is PC A and at least one SLAVE is heard |
| MASTER | on, brief dips | target is a SLAVE; it dips for 20 ms on each forwarded report |
| MASTER | fast flash for 0.4 s | a target request was rejected (that SLAVE is not ready) |
| SLAVE | blinks once per second | no link to the MASTER |
| SLAVE | off, brief flashes | link up; flashes on keyboard and mouse traffic |

5. Press the **SLAVE1** button on the MASTER. Keyboard and mouse input of PC A now goes to the PC of
   SLAVE1. The **PC A** button always brings it back. A SLAVE is *ready* when the MASTER hears it and
   its PC has enumerated the USB device; a request for a SLAVE that is not ready is rejected.

## 10. Troubleshooting

| Symptom | Check |
|---|---|
| A PC does not see the board at all | Use a data cable. Measure the 1.5 kΩ pull-up on USB D+. Check that the 8 MHz crystal works: without it the firmware falls back to 48 MHz and USB enumeration may fail. |
| MASTER blinks once per second forever | TX and RX swapped or not crossed, GND missing, wrong pin pair for the channel, or the SLAVE has no power or is not programmed. |
| A board has the wrong role | The strap is read only at power-up: unplug and plug again. The MASTER needs PB8 to GND; a SLAVE must have PB8 open. Check that the wire is really on PB8 (next to PB9 and PB7). |
| A button does nothing | The button must connect the pin to GND. A rejected request flashes the LED quickly: the SLAVE is not ready (not heard, or its PC has not enumerated it). |
| The link works only sometimes | Loose jumper wires or wires that are too long for a 1 Mbit/s signal; use short wires. |
| The board does not start after programming | BOOT0 jumper must be at 0. Write both binaries again. Press RESET twice quickly to force the bootloader. |

## 11. Optional: JTAG for Vivado (firmware 4.01)

With firmware 4.01 the MASTER is also a JTAG adapter for the Xilinx Vivado hardware manager. Write
`images/usbkm-firmware-4.01.bin` to the boards and add five wires to the MASTER:

![JTAG pins](hand-wiring/jtag-pins.svg)

| MASTER pin | To the target | Direction |
|---|---|---|
| PA5 | TCK | board to target |
| PA7 | TDI | board to target |
| PA6 | TDO | target to board |
| PA4 | TMS | board to target |
| GND | GND | |

3.3 V logic only; do not connect the board's 3.3 V pin to a powered target. Then run
`python tools/xvc/xvc_bridge.py` on PC A and add the virtual cable `localhost:2542` in Vivado; the steps are in
`../README.md` (*Using Vivado*) and `../docs/xvc.md`. The keyboard and mouse sharing keeps working during
JTAG use. If you use the carrier board instead, the same signals are on its J10.

## 12. Not needed

The carrier board also has an I2C OLED header, an SPI LCD header and a spare IO header. Firmware 4.00
does not use them; leave those pins unconnected when hand-wiring.

If you would rather not wire by hand, the carrier board is in
[`02-4board-th-hole-A01`](02-4board-th-hole-A01/).

Licence: MIT, see [`LICENSE`](LICENSE).
