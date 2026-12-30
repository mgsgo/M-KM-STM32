/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* XVC (JTAG) function. Origin: written for this project and its companion
 * STM32F103 JTAG adapter project; no third-party code. See THIRD_PARTY.md. */
/* Hardware layer below jtag_io.c.
 *   firmware : inline register access here + jtag_hw.c
 *   host test: test/sim_hw.c (pin/TAP model), selected by -DHOST_TEST
 * Only PA4 (TMS), PA5 (TCK) and PA7 (TDI) are ever driven, and only between
 * jhw_enable() and jhw_release(). PB1 (same net as PA6 by the wire) is only ever
 * configured as a floating input. */
#ifndef JTAG_HAL_H
#define JTAG_HAL_H

#include <stdint.h>

/* GPIOA bit masks */
#define PIN_TMS     (1u << 4)
#define PIN_TCK     (1u << 5)
#define PIN_TDO     (1u << 6)
#define PIN_TDI     (1u << 7)

/* One SPI1 transfer, complete with GPIO <-> AF switching. */
typedef struct {
    uint8_t br;         /* SPI BR field */
    uint8_t cpol;       /* = TCK idle level */
    uint8_t cpha;
    uint8_t lsb;
    uint8_t last_tdi;   /* PA7 level to leave behind */
} jspi_t;

/* PB1 floating. Returns 1 if the DWT cycle counter runs (missing on some clones). */
int      jhw_init(void);
void     jhw_enable(void);      /* TCK = 0, TDI = 0, TMS = 1 driven, TDO input + pull-up, SPI1/DMA on */
void     jhw_release(void);     /* PA4..PA7, PB0 floating, SPI1 and DMA1 Ch2/3 reset */
/* out and in may be the same buffer. */
void     jhw_spi(const jspi_t *c, const uint8_t *out, uint8_t *in, uint32_t n);

#ifdef HOST_TEST
void     sim_out(uint32_t set, uint32_t clr);
uint32_t sim_tdo(void);
uint32_t sim_cyc(void);
static inline void     hal_out(uint32_t set, uint32_t clr) { sim_out(set, clr); }
static inline uint32_t hal_tdo(void) { return sim_tdo(); }
static inline uint32_t hal_cyc(void) { return sim_cyc(); }
#else
#include "mcu_regs.h"
/* One BSRR write changes TCK and the data lines in the same bus cycle. */
static inline void     hal_out(uint32_t set, uint32_t clr) { GPIOA->BSRR = set | (clr << 16); }
static inline uint32_t hal_tdo(void) { return (GPIOA->IDR >> 6) & 1u; }
static inline uint32_t hal_cyc(void) { return DWT->CYCCNT; }
#endif

#endif /* JTAG_HAL_H */
