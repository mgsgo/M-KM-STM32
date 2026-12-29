/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * link.ld - USB-KM application (MASTER/SLAVE image) for STM32F103C8.
 *
 * The bootloader owns 0x08000000..0x08001FFF (code + device-ID page). The
 * application is linked at 0x08002000 with its vector table first, and is
 * limited to 56 KB of flash and 20 KB of RAM (docs/spec/02 section 1).
 */

ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08002000, LENGTH = 56K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 20K
}

/* Initial main stack pointer: top of the 20 KB RAM (0x20005000). */
_estack = ORIGIN(RAM) + LENGTH(RAM);

/* Space kept free for the main stack below _estack. */
_min_stack = 0x800;

SECTIONS
{
    .isr_vector ORIGIN(FLASH) :
    {
        KEEP(*(.isr_vector))
    } > FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    } > FLASH

    /* No exception tables are used (C only), but keep stray ARM index
     * sections in flash instead of letting them become orphans. */
    .ARM.exidx :
    {
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
    } > FLASH

    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data .data.*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT> FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    ASSERT(_ebss + _min_stack <= _estack, "RAM overflow: not enough room for the stack")

    /DISCARD/ :
    {
        *(.comment)
        *(.ARM.attributes)
        *(.note .note.*)
    }
}
