/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * hw.h - clock tree, 1 ms tick, LED, D+ pulse and reset helpers used in DFU
 * mode (spec 03 sections 1 and 8).
 */
#ifndef BL_HW_H
#define BL_HW_H

#include <stdint.h>

/* Switch to the PLL (HSE x 9 = 72 MHz, or HSI/2 x 12 = 48 MHz without a
 * crystal). Returns the resulting core clock in Hz. */
uint32_t hw_clock_init(void);

/* SysTick as a free-running 1 ms counter without interrupt. */
void hw_tick_init(uint32_t core_hz);

/* Returns 1 once per elapsed millisecond (reads and clears COUNTFLAG). */
int hw_tick_elapsed(void);

/* GPIOA + GPIOC clocks on, PC13 as push-pull output, LED off. */
void hw_gpio_init(void);
void hw_led_toggle(void);

/* Hold PA12 (D+) low for 20 ms, then release it as floating input. */
void hw_usb_dp_pulse(void);

/* DSB + SYSRESETREQ, never returns. */
__attribute__((noreturn)) void hw_system_reset(void);

#endif /* BL_HW_H */
