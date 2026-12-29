/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * uart.h - interrupt-driven USART1..3 with ring buffers and TX pin gating
 * (docs/spec/05 section 2).
 *
 * Channel numbers are 0-based here: 0 = ch1 (USART1), 1 = ch2, 2 = ch3.
 */
#ifndef APP_UART_H
#define APP_UART_H

#include <stdint.h>

#define SERPORT_COUNT 3u

/* Configure one channel at 1 Mbit/s. The TX pin starts gated off. */
void serport_open(unsigned ch);

/* Queue n bytes, all or nothing. Returns 1 if queued, 0 if not enough room. */
int serport_put(unsigned ch, const uint8_t *data, unsigned n);

/* Free bytes in the TX ring. */
unsigned serport_space(unsigned ch);

/* Pop one received byte. Returns 1 if a byte was available. */
int serport_get(unsigned ch, uint8_t *byte);

/* TX pin gating (back-power protection): 1 = AF push-pull, 0 = floating. */
void serport_gate(unsigned ch, int enable);
int serport_gated(unsigned ch);

/* TX ring empty and the last stop bit has left the shifter (SR.TC). */
int serport_drained(unsigned ch);

#endif /* APP_UART_H */
