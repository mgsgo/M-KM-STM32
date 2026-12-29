# Built images, version 4.00

Ready-to-write binaries for the STM32F103C8 "Blue Pill", built from `firmware/v400` and `bootloader` of this repository
with `arm-none-eabi-gcc` 13.3.1. MIT licence (see `../LICENSE`); no libgcc or libc code is linked in.

| File | Write to | Contents |
|---|---|---|
| `usbkm-bootloader-4.00.bin` | `0x08000000` | USB DFU bootloader |
| `usbkm-firmware-4.00.bin` | `0x08002000` | application, the same file for MASTER and SLAVE (role chosen by the PB8 strap) |

Checksums are in `SHA256SUMS`.

## First installation (SWD programmer)

With STM32CubeProgrammer and an ST-Link:

    STM32_Programmer_CLI -c port=SWD mode=UR -d usbkm-bootloader-4.00.bin 0x08000000 -v
    STM32_Programmer_CLI -c port=SWD mode=UR -d usbkm-firmware-4.00.bin 0x08002000 -v -rst

Do **not** do a full chip erase on a board that was already set up: the page at `0x08001C00` holds
the generated serial number.

## Updates over USB

A board that already has the bootloader takes the application through USB DFU 1.1
(`1209:0001`, transfer size 1024 bytes, application base `0x08002000`). The bootloader enters DFU
mode on request from the running firmware, on a quick double reset, or when there is no valid
application.
