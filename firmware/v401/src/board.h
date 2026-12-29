/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * board.h - GPIO helpers, LED, role strap, USB D+ pulse and the bootloader
 * handshake through the backup registers.
 */
#ifndef APP_BOARD_H
#define APP_BOARD_H

#include <stdint.h>

#include "mcu_regs.h"

/* Set the 4-bit CNF:MODE nibble of one pin (0..15). */
void gpio_config(GPIO_TypeDef *port, unsigned pin, unsigned nibble);

/* Input with pull-up (nibble 0x8 and ODR bit = 1). */
void gpio_input_pullup(GPIO_TypeDef *port, unsigned pin);

/* Enable GPIOA/B/C clocks and make PC13 a push-pull output, LED off. */
void board_gpio_init(void);

/* LED on PC13 is active low: lit = drive low. */
void led_set(int lit);

/* PB8 strap: pull-up, settle 2 ms, 5 samples 1 ms apart, >= 3 low = MASTER.
 * Returns 1 for MASTER, 0 for SLAVE. */
int board_role_is_master(void);

/* Drive PA12 (D+) low for 10 ms, then release it as a floating input. */
void board_usb_dp_pulse(void);

/* Close the bootloader double-tap window once: call on every 1 ms tick; it
 * acts on the first call with now >= 500 and never again. */
void board_double_tap_task(uint32_t now);

/* Software entry into the bootloader: BKP_DR1 = 0x424C, then reset. */
void board_enter_bootloader(void) __attribute__((noreturn));

#endif /* APP_BOARD_H */
