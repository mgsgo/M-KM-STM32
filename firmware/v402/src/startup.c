/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * startup.c - vector table, reset handler and fault handlers.
 *
 * The image lives behind the bootloader at 0x08002000. The reset handler
 * points SCB_VTOR at this table before anything else (docs/spec/02 section 6
 * item 1), then initialises .data/.bss and calls main().
 *
 * Every fault (NMI, HardFault, MemManage, BusFault, UsageFault) requests a
 * system reset at once. A crash inside the first 500 ms therefore lands in
 * the bootloader (double-tap window still open). Unused interrupts spin.
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "flash_layout.h"
#include "irq_handlers.h"

/* Symbols from link.ld */
extern uint32_t _estack;
extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss;

int main(void);

typedef void (*vector_fn)(void);

/* Number of external interrupt lines of a medium-density STM32F103
 * (0 = WWDG ... 42 = USBWakeUp). */
#define EXT_IRQ_COUNT 43u

#define CORE_VECTORS  16u

#define UNUSED Unused_Handler
#define U8X    UNUSED, UNUSED, UNUSED, UNUSED, UNUSED, UNUSED, UNUSED, UNUSED

/* The positional external entries below must line up with these. */
#if USART1_IRQn != 37u || USART2_IRQn != 38u || USART3_IRQn != 39u
#error "vector table layout assumes USART1..3 at IRQ 37..39"
#endif

__attribute__((section(".isr_vector"), used))
const vector_fn app_vector_table[CORE_VECTORS + EXT_IRQ_COUNT] = {
    [0]  = (vector_fn)(uintptr_t)&_estack,
    [1]  = Reset_Handler,
    [2]  = Trap_Handler,       /* NMI */
    [3]  = Trap_Handler,       /* HardFault */
    [4]  = Trap_Handler,       /* MemManage */
    [5]  = Trap_Handler,       /* BusFault */
    [6]  = Trap_Handler,       /* UsageFault */
    [7]  = 0, [8] = 0, [9] = 0, [10] = 0,
    [11] = Unused_Handler,     /* SVCall */
    [12] = Unused_Handler,     /* DebugMonitor */
    [13] = 0,
    [14] = Unused_Handler,     /* PendSV */
    [15] = SysTick_Handler,
    /* external IRQ 0..36 */
    U8X, U8X, U8X, U8X, /* 0..31 */
    UNUSED, UNUSED, UNUSED, UNUSED, UNUSED, /* 32..36 */
    USART1_IRQHandler,  /* 37 */
    USART2_IRQHandler,  /* 38 */
    USART3_IRQHandler,  /* 39 */
    UNUSED, UNUSED, UNUSED, /* 40..42 */
};

void Reset_Handler(void)
{
    uint32_t words, k;

    /* First action: use this image's vector table. */
    SCB->VTOR = KM_APP_VECTOR_ADDR;

    /* Initialised data: copy the load image from flash to RAM. */
    words = (uint32_t)(&_edata - &_sdata);
    for (k = 0; k < words; k++)
        (&_sdata)[k] = (&_sidata)[k];
    /* Zero-initialised data. */
    words = (uint32_t)(&_ebss - &_sbss);
    for (k = 0; k < words; k++)
        (&_sbss)[k] = 0u;

    (void)main();
    for (;;) {
    }
}

/* Any fault: complete outstanding writes, then request a system reset. */
static inline void sync_writes(void)
{
    __asm__ volatile ("dsb" ::: "memory");
}

void Trap_Handler(void)
{
    sync_writes();
    SCB->AIRCR = KM_AIRCR_SYSRESET;
    sync_writes();
    while (1) {
        /* the reset takes effect within a few cycles */
    }
}

void Unused_Handler(void)
{
    while (1) {
        /* an interrupt that is never enabled */
    }
}
