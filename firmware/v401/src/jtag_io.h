/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* XVC (JTAG) function. Origin: written for this project and its companion
 * STM32F103 JTAG adapter project; no third-party code. See THIRD_PARTY.md. */
/* JTAG engine: clock mapping, GPIO bit-bang and SPI1+DMA paths. TCK idles low.
 * Hardware independent (pins only through jtag_hal.h), so the same file runs in the
 * host simulation. Derived from the author's own JTAG adapter engine. */
#ifndef JTAG_IO_H
#define JTAG_IO_H

#include <stdint.h>

/* TCK limits. The lowest SPI BR 2 = /8 = 9 MHz at 72 MHz. The slow limit keeps one
 * TCK period, the smallest unit of work, at 1 ms. */
#define JIO_BR_MIN      2u
#define JIO_MAX_NS      1000000u

typedef struct {
    uint8_t  spi_br;        /* SPI1 BR field 2..7 (fPCLK / 2^(BR+1)), 0 = bit-bang only */
    uint32_t half;          /* bit-bang half period in core cycles */
    uint32_t ns;            /* resulting TCK period, whole ns (rounded down) */
} jclk_t;

/* Pure function: fastest clock whose period is not below ns (within the limits). */
jclk_t   jclk_map(uint32_t hclk, uint32_t ns);

void     jio_init(uint32_t hclk);               /* pins stay as they are */
void     jio_enable(void);
void     jio_release(void);
uint32_t jio_set_period(uint32_t ns);           /* returns the real period */
uint32_t jio_period_ns(void);

int      jio_spi_ok(void);                      /* SPI path usable at this clock */
/* Work limits for one call, so that it takes about 0.25 - 0.45 ms. */
uint32_t jio_byte_budget(void);                 /* bytes for jio_shift_bytes */
uint32_t jio_bit_budget(void);                  /* bits (over all jio_shift_bits calls) */

/* n bytes through SPI1 with TMS = 0, LSB first, TDO replaces TDI in buf. */
void     jio_shift_bytes(uint8_t *buf, uint32_t n);
/* n (1..8) clocks by bit-bang, bit i of tms/tdi/result = clock i. */
uint32_t jio_shift_bits(uint32_t tms, uint32_t tdi, uint32_t n);

extern uint8_t g_jio_force_bb;                  /* test hook: never use SPI */

#endif /* JTAG_IO_H */
