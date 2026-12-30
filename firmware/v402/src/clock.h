/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * clock.h - system clock (72 MHz from HSE, 48 MHz HSI fallback) and the
 * 1 ms SysTick time base.
 */
#ifndef APP_CLOCK_H
#define APP_CLOCK_H

#include <stdint.h>

/* Millisecond counter, incremented by the SysTick interrupt. */
extern volatile uint32_t g_ms_now;

static inline uint32_t ms_now(void)
{
    return g_ms_now;
}

/* PLL setup exactly as the bootloader does it (docs/spec/03 section 1). */
void clk_setup_pll(void);

/* Core clock after clk_setup_pll(): 72 MHz (HSE) or 48 MHz (HSI fallback). */
uint32_t clock_sysclk_hz(void);
/* APB2 = core clock, APB1 = core clock / 2. */
uint32_t clock_pclk2_hz(void);
uint32_t clock_pclk1_hz(void);

/* SysTick: reload = core/1000 - 1, core clock, interrupt, enabled. */
void systick_init(void);

/* Busy-wait at least n milliseconds (at most n + 1) on the SysTick counter. */
void clk_wait_ms(uint32_t n);

#endif /* APP_CLOCK_H */
