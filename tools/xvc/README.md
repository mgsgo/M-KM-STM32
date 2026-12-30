# XVC PC tools (JTAG through the MASTER board)

Licence: MIT (see `../../LICENSE`). Written for this project; no code from other projects.

| File | Purpose |
|---|---|
| `xvc_bridge.py` | XVC 1.0 TCP server: Vivado on one side, the MASTER's USB interface 1 on the other |
| `xvc_winusb.py` | Windows USB access (opens only the XVC interface, so `UsbKmHost.exe` can keep running) |

They work with a MASTER board that runs firmware **4.01** (`../../firmware/v401`). What the function
is, the pins and the protocol are in [`../../docs/xvc.md`](../../docs/xvc.md); how to connect Vivado is in the
[top-level README](../../README.md#using-vivado-xvc-firmware-401).

## Use

Windows needs Python 3 only (no driver install, no packages). On Linux and macOS install `pyusb` and
`libusb-package` first; that path was not tested.

    python xvc_bridge.py --list            boards with the XVC function and their serial numbers
    python xvc_bridge.py --selftest        read the IDCODEs of the target, shift random data, report the speed
    python xvc_bridge.py                   run the server on 127.0.0.1:2542 (Ctrl-C ends it)
    python xvc_bridge.py --disable         release the JTAG pins (after a crash, or to free J10 for the LCD)

| Option | Meaning |
|---|---|
| `--serial SN` | choose a board when several are connected |
| `--port`, `--bind` | TCP port (default 2542) and address (default 127.0.0.1). XVC has no authentication: use `--bind 0.0.0.0` only on a trusted network |
| `--tck HZ` | highest TCK (default 9 MHz). Lower it for long or loose wires |
| `--max-vector` | vector size told to the client (default 8192 bytes; the board takes 2048 bytes at a time) |
| `--min-latency-ms`, `--slow-phase-s` | reply delay while the chip is scanned (default 20 ms, at least 5 s), see below |
| `--enable-only`, `--disable` | JTAG pins on or off, then exit |
| `--enter-bl --serial SN` | restart the board into its USB bootloader |
| `--vid`, `--pid` | USB IDs in hex (default 1209:0002) |
| `-v` | log every command |

The server handles one client at a time. It switches the JTAG pins on when it opens the board and off when it
ends. If the program is killed the pins stay on: run `--disable` or replug the board.

## Why the replies are delayed at first

Replies of the start of a connection are held back until 20 ms after the request. Without that delay
the Vivado hardware server very often ends the scan with "No devices detected" (in a series of 6 connections
only 1 succeeded; with 20 ms delay 8 of 8 succeeded). The delay only affects the chip scan; programming and ILA
captures run at full speed afterwards. Other XVC clients do not need it: use `--min-latency-ms 0`.

The delay lasts at least `--slow-phase-s` seconds (5) and then until the scan has ended, which is a pause of
0.5 s between two shifts (20 s at most). The chip scan of Vivado 2025.2.1 is 275 to 340 shifts and takes 6.5 to
8.3 s with the delay. An earlier version of the program ended the delay after a fixed 5 s, in the middle of the
scan, and the first connection failed now and then with "No devices detected" (the next try worked). With the
scan-based end, 7 connections that each started Vivado from scratch all succeeded. The log (`-v`) is written
line by line, so a failed connection leaves its trace.

| Dependency | When | Licence (not included here) |
|---|---|---|
| Python 3 standard library, WinUSB, SetupAPI | Windows | PSF; part of Windows |
| pyusb | Linux / macOS only | BSD-3-Clause |
| libusb-package (bundles libusb) | Linux / macOS only | Apache-2.0; libusb is LGPL-2.1-or-later |
