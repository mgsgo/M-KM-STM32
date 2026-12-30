# Built images

Ready-to-write binaries for the STM32F103C8 "Blue Pill", built from `bootloader/` and `firmware/` of this
repository with `arm-none-eabi-gcc` 13.3.1. MIT licence (see `../LICENSE`); no libgcc or libc code is linked in.

| File | Write to | Contents |
|---|---|---|
| `usbkm-bootloader-4.00.bin` | `0x08000000` | USB DFU bootloader, used with both firmware versions |
| `usbkm-firmware-4.00.bin` | `0x08002000` | application 4.00 (`firmware/v400`), the same file for MASTER and SLAVE (role chosen by the PB8 strap) |
| `usbkm-firmware-4.01.bin` | `0x08002000` | application 4.01 (`firmware/v401`): 4.00 plus the XVC JTAG function of the MASTER, also the same file for both roles |
| `usbkm-firmware-4.02.bin` | `0x08002000` | application 4.02 (`firmware/v402`): 4.01 plus a test picture on the OLED and the LCD of the carrier board at MASTER start-up |

Checksums are in `SHA256SUMS`. Write **one** application file per board. Use the same version on all boards of
a system; MASTER and SLAVE of versions 4.01 and 4.02 were tested together. Choose 4.01 or 4.02 if you want
to use the MASTER as a JTAG adapter for Vivado ([`../docs/xvc.md`](../docs/xvc.md)), 4.02 if you also want the
display test of the carrier board, otherwise 4.00 is enough.

## First installation (SWD programmer)

With STM32CubeProgrammer and an ST-Link (replace the version in the file name as needed):

    STM32_Programmer_CLI -c port=SWD mode=UR -d usbkm-bootloader-4.00.bin 0x08000000 -v
    STM32_Programmer_CLI -c port=SWD mode=UR -d usbkm-firmware-4.02.bin 0x08002000 -v -rst

Do **not** do a full chip erase on a board that was already set up: the page at `0x08001C00` holds
the generated serial number.

## Updates over USB

A board that already has the bootloader takes the application through USB DFU 1.1
(`1209:0001`, transfer size 1024 bytes, application base `0x08002000`). The bootloader enters DFU
mode on request from the running firmware, on a quick double reset, or when there is no valid
application. Going from 4.00 to 4.01 or 4.02 (or back) only needs the new application file.
