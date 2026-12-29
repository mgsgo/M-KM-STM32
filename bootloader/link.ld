/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * Linker script for the USB-KM DFU bootloader (STM32F103, medium density).
 *
 * Flash: the bootloader owns pages 0..6 (7 KB). Page 7 (0x08001C00) is the
 * device-ID page and the application starts at 0x08002000, so the image
 * (code + rodata + .data load image) must end below 0x08001C00. The region
 * length below makes the linker fail if it does not.
 *
 * RAM: 20 KB, stack at the top (0x20005000). The serial generator hashes the
 * uninitialised words in 0x20002000..0x20002FFF as one entropy source, so
 * .data/.bss must stay below 0x20002000 and the stack must stay above
 * 0x20003000 (both asserted at the end of this file).
 */

ENTRY(bl_reset_handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 0x1C00
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 0x5000
}

_stack_top     = ORIGIN(RAM) + LENGTH(RAM);   /* 0x20005000 */
_stack_reserve = 0x800;                        /* 2 KB, far more than used */
_entropy_start = 0x20002000;
_entropy_end   = 0x20003000;

SECTIONS
{
    .vectors ORIGIN(FLASH) :
    {
        KEEP(*(.vectors))
    } > FLASH

    .text :
    {
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    } > FLASH

    /* Nothing in this design needs unwind tables; discard them. */
    /DISCARD/ :
    {
        *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.note*)
    }

    .data :
    {
        . = ALIGN(4);
        _data_start = .;
        *(.data .data.*)
        . = ALIGN(4);
        _data_end = .;
    } > RAM AT > FLASH
    _data_load = LOADADDR(.data);

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > RAM

    _image_end = _data_load + (_data_end - _data_start);
}

ASSERT(_image_end <= 0x08001C00, "bootloader image overlaps the device-ID page")
ASSERT(_bss_end <= _entropy_start, ".data/.bss reach into the entropy window")
ASSERT(_stack_top - _stack_reserve >= _entropy_end, "stack reserve overlaps the entropy window")
