# Hardware

USB-KM runs on STM32F103C8 "Blue Pill" class boards. Clone MCUs work too. Every board carries
the same bootloader and the same application image. A strap pin selects the role at power-up.

- **MASTER**: plugged into PC A, the PC that has the physical keyboard and mouse.
- **SLAVE 1..3**: each plugged into one controlled PC (PC B, C, D).

The MCU has no USB host. The keyboard and mouse stay on PC A, and the PC A host program sends
their input to the MASTER over USB.

The pin and timing constants used by the firmware are in `include/board_pins.h`.

## Pin table

| Function | Pin | Direction / mode | Notes |
|---|---|---|---|
| Role strap | PB8 | input, internal pull-up | Read only at power-up. GND = MASTER, open = SLAVE. |
| UART ch1 TX | PA9 (USART1) | AF push-pull | MASTER: link to SLAVE1. SLAVE: its only link, to the MASTER. |
| UART ch1 RX | PA10 (USART1) | input, pull-up | |
| UART ch2 TX | PA2 (USART2) | AF push-pull | MASTER only: link to SLAVE2 |
| UART ch2 RX | PA3 (USART2) | input, pull-up | MASTER only |
| UART ch3 TX | PB10 (USART3) | AF push-pull | MASTER only: link to SLAVE3 |
| UART ch3 RX | PB11 (USART3) | input, pull-up | MASTER only |
| Button "PC A" | PB9 | input, pull-up, to GND | MASTER only |
| Button "SLAVE1" | PB5 | input, pull-up, to GND | MASTER only |
| Button "SLAVE2" | PB14 | input, pull-up, to GND | MASTER only |
| Button "SLAVE3" | PB15 | input, pull-up, to GND | MASTER only |
| Bootloader button | PB13 | input, pull-up, to GND | Sampled only by the bootloader at reset. Every board. |
| LED | PC13 | push-pull output, active low | The usual on-board LED |
| USB D- / D+ | PA11 / PA12 | USB | The board has a fixed 1.5 kOhm pull-up on D+. The firmware briefly drives PA12 low to force re-enumeration. |
| SWD | PA13 / PA14 | debug | Reserved. Do not reuse. |

Clock: an 8 MHz crystal (HSE) gives a 72 MHz core clock. Without a working crystal the
firmware falls back to HSI and runs at 48 MHz. USB timing is then outside specification, so
enumeration may be unreliable.

Some old documents put the SLAVE2/SLAVE3 buttons on PB6/PB7. The firmware uses PB14/PB15.

## Wiring between MASTER and SLAVEs

Each SLAVE is joined to one MASTER UART channel with three wires:

```
 MASTER                          SLAVE n (always uses its USART1)
 ch n TX  ---------------------> PA10 (RX)
 ch n RX  <--------------------- PA9  (TX)
 GND      ---------------------- GND
```

| SLAVE | MASTER TX | MASTER RX | SLAVE TX | SLAVE RX |
|---|---|---|---|---|
| SLAVE1 | PA9 | PA10 | PA9 | PA10 |
| SLAVE2 | PA2 | PA3 | PA9 | PA10 |
| SLAVE3 | PB10 | PB11 | PA9 | PA10 |

- The link runs at 1 Mbit/s, 8N1, with no flow control. TX and RX are crossed, and the boards
  share a common ground.
- **Do not connect any power line between boards.** Each board takes its power from the USB
  port of its own PC.
- Leave unused MASTER channels unconnected. Their RX pull-up holds the line idle-high.

### TX gating (back-power protection)

A UART TX line idles high. If one board is powered and its peer is not, that idle-high level
can feed the unpowered board through the protection diode on its RX pin. The board then sits
half-powered and does not reset properly when its USB power arrives. To prevent this, the
firmware switches TX pins to floating inputs while a link is down:

- **MASTER**: all three TX pins start gated off. A channel's TX is enabled only after a
  SLAVE_REPORT has been heard from that SLAVE. It is gated off again when that SLAVE goes
  silent for 500 ms.
- **SLAVE**: TX is gated off while the link is down. Every 500 ms it drives TX for about
  80 microseconds to send a probe report, then releases the line. The MASTER answers by
  enabling its TX.

## Role strap

- PB8 tied to GND selects **MASTER**. PB8 left open selects **SLAVE**. The internal pull-up
  holds an open pin high.
- The firmware samples PB8 five times, 1 ms apart, after a 2 ms settle time. Three or more low
  samples select MASTER.
- The role is read only at start-up. Changing it takes a reset.

## Buttons (MASTER)

| Button | Pin | Action |
|---|---|---|
| PC A | PB9 | Input goes back to PC A. This always works. |
| SLAVE1 | PB5 | Input goes to SLAVE1, if it is ready |
| SLAVE2 | PB14 | Input goes to SLAVE2, if it is ready |
| SLAVE3 | PB15 | Input goes to SLAVE3, if it is ready |

- Each button connects its pin to GND. The internal pull-up is used, so no resistor is needed.
- Buttons are debounced for 20 ms. Only the press acts; release does nothing.
- A SLAVE is **ready** when the MASTER hears it *and* its PC has enumerated its USB device. A
  request for a SLAVE that is not ready is rejected, and the LED flashes fast for 400 ms.

## Bootloader entry

The first 7 KB of flash hold a USB DFU bootloader (VID:PID 1209:0001). It updates the
application without a debugger. It is entered in any of these ways:

| Way | How |
|---|---|
| Software | The host program asks the board to enter its bootloader (normal update path). |
| RESET double-tap | Press RESET a second time within about 0.5 s after the application starts. This does not work right after power-on. |
| Early crash | The application resets (for example from a fault) within about 0.5 s of starting. |
| PB13 low at reset | Hold the bootloader button (PB13 to GND) while pressing RESET or plugging in. |
| No valid application | Empty or partly written application area. |

The bootloader leaves DFU mode by resetting into the application after a completed download
or a DFU_DETACH.

Backup registers lose their contents when all power is removed, so a cold power-on never
lands in the bootloader by accident.

## LED (PC13, active low)

| Firmware | Condition | LED |
|---|---|---|
| Bootloader | dfuIDLE | slow blink (toggles every 500 ms) |
| Bootloader | any other DFU state, including an error | fast blink (toggles every 50 ms) |
| MASTER | a target request was rejected less than 400 ms ago | fast flash (50 ms) |
| MASTER | target is a SLAVE | on, blinks off for 20 ms on each forwarded report |
| MASTER | no SLAVE heard | 1 Hz blink |
| MASTER | target PC A, at least one SLAVE heard | off |
| SLAVE | link to MASTER down | 1 Hz blink |
| SLAVE | link up | off, flashes on for 20 ms on keyboard/mouse traffic |

For the MASTER, the first matching row wins.

## USB identities

| Firmware | VID:PID | Windows driver |
|---|---|---|
| Bootloader | 1209:0001 | WinUSB (automatic, MS OS 2.0) |
| MASTER application | 1209:0002 | WinUSB (automatic, MS OS 2.0) |
| SLAVE application | 1209:0003 | inbox HID (keyboard, mouse, consumer control) |

VID 0x1209 with PIDs 0x0001-0x0003 are pid.codes **test** PIDs. They are fine for private use,
but replace them with allocated PIDs before you distribute hardware.

## JTAG pins (firmware 4.01)

Firmware 4.01 can use four pins of the MASTER as a JTAG port (Xilinx Virtual Cable, see [`xvc.md`](xvc.md)):

| Function | Pin | Direction / mode |
|---|---|---|
| TCK | PA5 | push-pull output while enabled |
| TDI | PA7 | push-pull output while enabled |
| TMS | PA4 | push-pull output while enabled |
| TDO | PA6 | input with pull-up while enabled |

All four are floating inputs until the PC program enables them. In 4.01 PB0 and PB1 are never driven. These are the
SPI pins of the display connector J10 of the carrier board: use the display or the JTAG target, not both.

## Displays on the carrier board (firmware 4.02)

Firmware 4.02 draws a test picture on both displays when the MASTER starts (see
[`../firmware/v402/README.md`](../firmware/v402/README.md)):

| Display | Connector | Pins | Controller |
|---|---|---|---|
| OLED 0.96", 128 x 64 | J9 | PB6 SCL, PB7 SDA (I2C1, 400 kHz, address 0x3C or 0x3D), pull-ups R1/R2 on the board | SSD1306 |
| LCD 2.0", 240 x 320 | J10 | PA5 SCK, PA7 MOSI, PA4 CS (held low), PB0 DC; J10 pin 5 (RST of the LCD, PA6) not driven | ST7789V, write only |

The pictures are turned to match the way the modules sit on the board: OLED 64 x 128 portrait, LCD 320 x 240
landscape. J10 pin 5 is PA6 on A02; an A01 board needs the jumper from PA6 to J10 pin 5 (all firmware assumes it, PB1 is
never driven). The LCD pins are the JTAG pins: the firmware gives them back (floating inputs) when the
PC program enables JTAG, and the LCD keeps its picture.
