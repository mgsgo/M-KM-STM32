/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* XVC (JTAG) function. Origin: written for this project and its companion
 * STM32F103 JTAG adapter project; no third-party code. See THIRD_PARTY.md. */
/*
 * JTAG engine (hardware independent part), taken from the author's JTAG adapter without its MPSSE
 * opcode variants. One TCK cycle, TCK idle low:
 *   TMS/TDI change with (or after) the falling edge, TDO is read just before the
 *   rising edge, the target samples TMS/TDI on it and changes TDO on the falling
 *   edge. SPI mode 0 has exactly this order (it samples on the rising edge).
 */
#include <stdint.h>
#include "jtag_io.h"
#include "jtag_hal.h"

uint8_t g_jio_force_bb;

static struct {
    uint32_t hclk;
    uint8_t  dwt;
    jclk_t   clk;
} J;

#define BB_MIN_HALF 8u      /* below this the bit-bang code is slower anyway */

/* ---- clock mapping ------------------------------------------------------- */

/* 64 / 32 bit division with a 32 bit quotient. The image links no libgcc, so
 * there is no __aeabi_uldivmod; this runs only when the TCK period changes. */
static uint32_t div_u64(uint64_t n, uint32_t d)
{
    uint64_t rem = 0u;
    uint32_t q = 0u;

    for (int i = 0; i < 64; i++) {
        rem = (rem << 1) | (n >> 63);
        n <<= 1;
        q <<= 1;
        if (rem >= d) {
            rem -= d;
            q |= 1u;
        }
    }
    return q;
}

jclk_t jclk_map(uint32_t hclk, uint32_t ns)
{
    jclk_t r;
    if (ns > JIO_MAX_NS)
        ns = JIO_MAX_NS;
    for (uint32_t br = JIO_BR_MIN; br <= 7u; br++) {
        uint32_t p = div_u64(1000000000ull << (br + 1u), hclk);
        if (p >= ns) {
            r.spi_br = (uint8_t)br;
            r.half = 1u << br;
            r.ns = p;
            return r;
        }
    }
    r.spi_br = 0;
    r.half = div_u64((uint64_t)hclk * ns + 1999999999ull, 2000000000u);
    r.ns = div_u64(2000000000ull * r.half, hclk);
    return r;
}

uint32_t jio_set_period(uint32_t ns)
{
    J.clk = jclk_map(J.hclk, ns);
    return J.clk.ns;
}

uint32_t jio_period_ns(void) { return J.clk.ns; }
int jio_spi_ok(void) { return J.clk.spi_br != 0u && !g_jio_force_bb; }

uint32_t jio_byte_budget(void)
{
    uint32_t br = J.clk.spi_br;         /* /16 or faster: 256 B <= 460 us */
    return br <= 3u ? 256u : (256u >> (br - 3u));
}

uint32_t jio_bit_budget(void)
{
    uint32_t h = J.clk.half < 24u ? 24u : J.clk.half;   /* the code needs about 50 cycles per bit */
    uint32_t n = 18000u / (2u * h);                     /* 250 us at 72 MHz */
    return n ? n : 1u;
}

/* ---- pins ---------------------------------------------------------------- */

void jio_init(uint32_t hclk)
{
    J.hclk = hclk;
    J.dwt = (uint8_t)jhw_init();
}

void jio_enable(void)  { jhw_enable(); }
void jio_release(void) { jhw_release(); }

/* ---- shifts -------------------------------------------------------------- */

static inline void bb_wait(uint32_t *t)
{
    uint32_t h = J.clk.half;
    if (h <= BB_MIN_HALF)
        return;
    if (J.dwt) {
        *t += h;                        /* edge timestamps: never faster than h */
        while ((int32_t)(hal_cyc() - *t) < 0) {}
    } else {
        /* No DWT (clone F103): one iteration takes >= 4 cycles, so this is at least
         * h cycles. Slower than requested, never faster. */
        for (volatile uint32_t k = h >> 2; k; k--) {}
    }
}

uint32_t jio_shift_bits(uint32_t tms, uint32_t tdi, uint32_t n)
{
    uint32_t in = 0, fall = 0;          /* TCK is low already before the first bit */
    uint32_t t = hal_cyc();
    for (uint32_t i = 0; i < n; i++) {
        uint32_t s = ((tms >> i) & 1u ? PIN_TMS : 0u) | ((tdi >> i) & 1u ? PIN_TDI : 0u);
        hal_out(s, (s ^ (PIN_TMS | PIN_TDI)) | fall);
        bb_wait(&t);
        in |= hal_tdo() << i;
        hal_out(PIN_TCK, 0);
        bb_wait(&t);
        fall = PIN_TCK;
    }
    hal_out(0, PIN_TCK);
    return in;
}

void jio_shift_bytes(uint8_t *buf, uint32_t n)
{
    jspi_t c;
    if (n == 0u)
        return;
    c.br = J.clk.spi_br;
    c.cpol = 0;
    c.cpha = 0;
    c.lsb = 1;
    c.last_tdi = buf[n - 1u] >> 7;
    hal_out(0, PIN_TMS);                /* TCK is low: no clock is made by this */
    jhw_spi(&c, buf, buf, n);
}
