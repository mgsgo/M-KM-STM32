/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * startup.c - vector table and reset entry.
 *
 * The bootloader never enables an interrupt, so only the Cortex-M3 system
 * exception slots are populated. Any fault requests a system reset: with a
 * valid application that boots the application, otherwise the bootloader
 * comes back (no reset loop can hide a usable application).
 *
 * The reset handler does not touch any clock or peripheral; it only copies
 * .data and clears .bss, then calls bl_main().
 */
#include <stdint.h>
#include "mcu_regs.h"
#include "hw.h"

extern uint32_t _stack_top;
extern uint32_t _data_start, _data_end, _data_load;
extern uint32_t _bss_start, _bss_end;

void bl_reset_handler(void);
void bl_fault_handler(void);
void bl_main(void);

typedef void (*bl_vector_t)(void);

/* Slot 0 is the initial stack pointer, slot 1 the reset handler. */
__attribute__((section(".vectors"), used))
static const bl_vector_t bl_vectors[16] = {
    (bl_vector_t)(uintptr_t)&_stack_top,
    bl_reset_handler,
    bl_fault_handler,   /* NMI */
    bl_fault_handler,   /* HardFault */
    bl_fault_handler,   /* MemManage */
    bl_fault_handler,   /* BusFault */
    bl_fault_handler,   /* UsageFault */
    0, 0, 0, 0,         /* reserved */
    bl_fault_handler,   /* SVCall */
    bl_fault_handler,   /* DebugMonitor */
    0,                  /* reserved */
    bl_fault_handler,   /* PendSV */
    bl_fault_handler,   /* SysTick (never enabled as an interrupt) */
};

void bl_fault_handler(void)
{
    hw_system_reset();
}

void bl_reset_handler(void)
{
    uint32_t *src = &_data_load;
    uint32_t *dst = &_data_start;

    while (dst < &_data_end)
        *dst++ = *src++;
    for (dst = &_bss_start; dst < &_bss_end; dst++)
        *dst = 0u;

    bl_main();
    for (;;) {
    }
}
