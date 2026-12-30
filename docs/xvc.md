# XVC: using the MASTER as a JTAG adapter for Vivado (firmware 4.01)

![XVC overview](figures/xvc-overview.svg)

## What it is

The **Xilinx Virtual Cable (XVC)** protocol lets the Vivado hardware server drive a JTAG cable that is
implemented somewhere else and reached over TCP. Firmware 4.01 turns the MASTER board into such a cable: a
PC program (`tools/xvc/xvc_bridge.py`) speaks XVC to Vivado on TCP port 2542 and talks to the MASTER over a
second USB interface; the MASTER shifts the JTAG data on four pins of the Blue Pill.

- The keyboard and mouse sharing keeps running while JTAG is used: the two functions have separate USB
  interfaces and the MASTER's main loop serves both.
- The SLAVE boards have no XVC code.
- The JTAG pins are floating inputs until the PC program enables them, and they are released when it ends.

## Pins and wiring

| JTAG signal | STM32 pin | Direction | J10 of the carrier board |
|---|---|---|---|
| TCK | PA5 | board to target | pin 3 |
| TDI | PA7 | board to target | pin 4 |
| TDO | PA6 | target to board | pin 5 (see below) |
| TMS | PA4 | board to target | pin 7 |
| GND | GND | | pin 1 |

- 3.3 V logic only. Do not connect the board's 3.3 V pin (J10 pin 2) to a powered target; the target needs its
  own power.
- PB1 is always a floating input. On carrier board **A01** J10 pin 5 is wired to PB1, not to PA6: the jumper wire from
  PA6 to J10 pin 5 is **required** ([`../hardware/02-4board-th-hole-A01/`](../hardware/02-4board-th-hole-A01/)), the firmware
  assumes it. Carrier board **A02** has PA6 on J10 pin 5 and prints the JTAG names (TCK, TDI, TDO, TMS) on the silkscreen
  ([`../hardware/04-4board-th-hole-A02/`](../hardware/04-4board-th-hole-A02/)).
- The SPI LCD header and JTAG share these pins: use one of them, never both at the same time.
- Hand-wired boards: [`../hardware/HAND-WIRING.md`](../hardware/HAND-WIRING.md), section on JTAG.

## Using it with Vivado

See the [README](../README.md#using-vivado-xvc-firmware-401) for the steps. In short: write
`images/usbkm-firmware-4.01.bin`, wire the pins above, run `python tools/xvc/xvc_bridge.py`, and in the Vivado
Hardware Manager add the virtual cable `localhost:2542`.

## USB protocol of the XVC interface

The XVC function is USB interface 1 of the MASTER (vendor class, WinUSB): bulk OUT endpoint 0x03 and bulk IN
endpoint 0x84, 64 bytes per packet. Descriptors: [`spec/12-v401-master-descriptors.md`](spec/12-v401-master-descriptors.md).
All numbers are little endian. Every frame starts in a new USB packet, there is one request at a time and one
reply per request.

    request   58 cmd seq16 len16 00 00       + len bytes of payload
    reply     59 cmd seq16 len16 status 00   + len bytes of payload (none on an error)

| cmd | Name | Request payload | Reply payload |
|---|---|---|---|
| 1 | INFO | none | u16 protocol version (1), u16 firmware version, u16 largest vector in bytes, u16 core clock in MHz, u32 TCK period in ns, u8 pins enabled, u8 display status (4.02, see `firmware/v402/README.md`; 0 before), 2 bytes 0 |
| 2 | SETTCK | u32 TCK period in ns | u32 period actually set |
| 3 | SHIFT | u32 number of bits, TMS vector, TDI vector | TDO vector; (bits + 7) / 8 bytes each |
| 4 | ENABLE | u8 0 or 1 | u8 state |
| 5 | BOOTLOADER | the 4 bytes `42 4F 4F 54` ("BOOT") | none; the board enters its bootloader after 20 ms |

| status | Meaning |
|---|---|
| 0 | OK |
| 1 | not a frame header (cmd and seq of the reply are 0); answered once, then ignored until a valid header arrives |
| 2 | unknown command |
| 3 | payload length does not fit the command |
| 4 | SHIFT while the pins are disabled |
| 5 | bad value (zero or too many bits, wrong BOOT key, ENABLE above 1) |

- **SHIFT** follows XVC 1.0: for every bit TMS and TDI are set, TDO is sampled just before TCK rises, then TCK
  pulses. Vectors are LSB first; unused bits of the last byte read 0. The largest vector is 2048 bytes
  (INFO reports it); the PC program splits longer shifts.
- **TCK** from 9 MHz to 1 kHz. The core clock is 72 MHz and SPI1 divides it by 8, 16, 32, 64, 128 or 256 (9, 4.5,
  2.25, 1.125, 0.5625, 0.28125 MHz); slower clocks are bit-banged. SETTCK picks the fastest clock whose period
  is not shorter than requested.
- **Engine.** Whole bytes with TMS = 0 are shifted by SPI1 with DMA1; everything else (TMS changes, the last bit
  of a scan, odd bits) is bit-banged with TMS and TDI set per bit.
- **Resynchronisation.** CLEAR_FEATURE(ENDPOINT_HALT) on both endpoints resets the data toggles and the frame
  parser; the PC program does this every time it opens the board. A request that stops in the middle is dropped
  after 1 second.

## Resources and limits

| | 4.00 | 4.01 |
|---|---|---|
| Image (text) | about 9.2 KB | about 12.4 KB |
| Static RAM (bss) | about 3.2 KB | about 7.4 KB (4 KB of it are the two shift vectors) |
| Longest time one `xvc_poll()` call keeps the main loop busy | | below 0.5 ms normally, about 1 ms at TCK 1 kHz |

- One client at a time. XVC has no authentication; the bridge listens on 127.0.0.1 unless told otherwise.
- The speed is limited by USB full speed and by three bytes (TMS, TDI, TDO) per data byte: a random-data test
  through the IDCODE register runs at about 1 Mbit/s.
- If `xvc_bridge.py` is killed, the pins stay enabled until `--disable` or a USB reset.

## What was tested

Hardware: MASTER (Blue Pill with a clone chip) and one SLAVE, both firmware 4.01; an XC7K325T board on jumper
wires, TCK 9 MHz; Windows 11; Vivado 2025.2.1; `UsbKmHost.exe` running.

| Test | Result |
|---|---|
| `xvc_bridge.py --selftest` | IDCODE read, 200 identical scans, random data through the register correct at about 1 Mbit/s |
| Vivado: open target, detect the device | works (about 25 s including the start of `hw_server`) |
| Vivado: program a 1.3 MB bitstream | works, about 10 s |
| Vivado: ILA capture of 4096 samples | works, all samples consecutive, about 0.4 s |
| 14 programmings in a row while keyboard and mouse were used on the SLAVE's PC | all succeeded, input kept working |

Not tested: Linux and macOS, programming the configuration flash (`.mcs`), JTAG chains with more than one
device, other XVC clients with 4.01, SLAVE boards 2 and 3.
