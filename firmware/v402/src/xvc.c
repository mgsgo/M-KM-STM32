/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* XVC (JTAG) function. Origin: written for this project and its companion
 * STM32F103 JTAG adapter project; no third-party code. See THIRD_PARTY.md. */
/*
 * XVC protocol and shift engine (hardware independent, see xvc.h for the frames).
 *
 * SHIFT works in place: TMS is stored in vec[0..], TDI in vec[XVC_MAX_VEC..] and
 * TDO replaces TDI bit by bit. Bits are clocked as soon as their TDI bytes are
 * there, and full reply packets go out while the rest is still being shifted.
 *
 *   whole vector bytes with TMS = 0  -> SPI1 + DMA (jio_shift_bytes)
 *   everything else                  -> bit-bang with TMS and TDI per bit (jio_shift_bits):
 *                                       TMS changes, incl. the last scan bit (TMS = 1
 *                                       together with data), and bits beside byte limits
 * SPI therefore always starts on a byte limit of the vectors: no bit re-alignment.
 */
#include <stdint.h>
#include "clock.h"
#include "mem.h"
#include "version.h"
#include "jtag_io.h"
#include "xvc.h"
#include "xvc_core.h"
#include "display.h"

#define RX_TIMEOUT_MS   1000u           /* incomplete request: forget it */
#define TCK_DEFAULT_NS  1000u
#define LO16(x)         ((uint8_t)((x) & 0xFFu))
#define HI16(x)         ((uint8_t)(((x) >> 8) & 0xFFu))

_Static_assert(XVC_MAX_VEC % 4u == 0u && 4u + 2u * XVC_MAX_VEC <= 0xFFFFu, "XVC_MAX_VEC");

enum { ST_HDR, ST_PAYLOAD, ST_REPLY };

static uint8_t vec[2u * XVC_MAX_VEC] __attribute__((aligned(4)));
#define TMS_VEC (vec)
#define TDI_VEC (vec + XVC_MAX_VEC)     /* TDO after the shift */

static struct {
    uint8_t  st, cmd, status;
    uint8_t  enabled, resync, shifting;
    uint8_t  bl;                        /* 0, 1 = armed */
    uint16_t seq, hclk_mhz;
    uint32_t len, got;                  /* payload length, received so far */
    uint32_t nbits, nbytes, pos;        /* SHIFT: size, bits done */
    const uint8_t *tx;                  /* reply payload */
    uint32_t tx_len, tx_off;            /* payload length, sent incl. header */
    uint32_t rx_ms, act_ms, bl_ms;
    uint8_t  small[16];
} X;

static inline uint32_t min_u32(uint32_t a, uint32_t b) { return a < b ? a : b; }

static uint32_t rd32(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* ---- life cycle ---------------------------------------------------------- */

void xvc_init(uint32_t hclk)
{
    memset(&X, 0, sizeof(X));
    X.hclk_mhz = (uint16_t)(hclk / 1000000u);
    X.act_ms = ms_now() - 1000u;
    jio_init(hclk);
    jio_set_period(TCK_DEFAULT_NS);
}

void xvc_enable(int on)
{
    if ((on != 0) == X.enabled)
        return;
    X.enabled = (uint8_t)(on != 0);
    if (on) {
        display_release();      /* J10 pins belong to the LCD until now */
        jio_enable();
    } else
        jio_release();
}

int xvc_is_enabled(void) { return X.enabled; }
int xvc_active(void) { return ms_now() - X.act_ms < 100u; }
int xvc_bl_requested(void) { return X.bl && (int32_t)(ms_now() - X.bl_ms) >= 0; }

void xvc_core_reset(void)
{
    X.st = ST_HDR;
    X.shifting = 0;
    X.resync = 0;
    X.tx_off = 0;
}

int xvc_core_can_rx(void) { return X.st != ST_REPLY; }

/* ---- requests ------------------------------------------------------------ */

static void reply(uint8_t status, const void *payload, uint32_t len)
{
    X.status = status;
    X.tx = (const uint8_t *)payload;
    X.tx_len = len;
    X.tx_off = 0;
    X.shifting = 0;
    X.st = ST_REPLY;
}

/* Header accepted: can the command run at all? */
static uint8_t check_header(void)
{
    uint32_t want;
    switch (X.cmd) {
    case XVC_CMD_INFO:       want = 0; break;
    case XVC_CMD_SETTCK:     want = 4; break;
    case XVC_CMD_ENABLE:     want = 1; break;
    case XVC_CMD_BOOTLOADER: want = 4; break;
    case XVC_CMD_SHIFT:
        if (X.len < 4u + 2u || X.len > 4u + 2u * XVC_MAX_VEC)
            return XVC_ERR_LEN;
        return X.enabled ? XVC_OK : XVC_ERR_DISABLED;
    default:
        return XVC_ERR_CMD;
    }
    return X.len == want ? XVC_OK : XVC_ERR_LEN;
}

/* nbits is there: from now on bits are clocked while the vectors still arrive. */
static void shift_begin(void)
{
    X.nbits = rd32(X.small);
    if (X.nbits == 0u || X.nbits > 8u * XVC_MAX_VEC) {
        X.status = XVC_ERR_PARAM;
        return;
    }
    X.nbytes = (X.nbits + 7u) >> 3;
    if (X.len != 4u + 2u * X.nbytes) {
        X.status = XVC_ERR_LEN;
        return;
    }
    X.pos = 0;
    X.tx = TDI_VEC;
    X.tx_len = X.nbytes;
    X.tx_off = 0;
    X.shifting = 1;
}

static void execute(void)
{
    uint8_t *p = X.small;

    if (X.status != XVC_OK) {
        reply(X.status, 0, 0);
        return;
    }
    switch (X.cmd) {
    case XVC_CMD_SHIFT:
        X.st = ST_REPLY;                /* the reply was set up by shift_begin() */
        break;
    case XVC_CMD_INFO:
        p[0] = XVC_PROTO_VERSION;   p[1] = 0;
        p[2] = LO16(KM_FW_VERSION);    p[3] = HI16(KM_FW_VERSION);
        p[4] = LO16(XVC_MAX_VEC);   p[5] = HI16(XVC_MAX_VEC);
        p[6] = LO16(X.hclk_mhz);    p[7] = HI16(X.hclk_mhz);
        wr32(p + 8, jio_period_ns());
        p[12] = X.enabled;
        p[13] = display_status();   /* DISP_ST_* bits (4.02) */
        p[14] = p[15] = 0;
        reply(XVC_OK, p, 16);
        break;
    case XVC_CMD_SETTCK:
        wr32(p, jio_set_period(rd32(p)));
        reply(XVC_OK, p, 4);
        break;
    case XVC_CMD_ENABLE:
        if (p[0] > 1u) {
            reply(XVC_ERR_PARAM, 0, 0);
            break;
        }
        xvc_enable(p[0]);
        reply(XVC_OK, p, 1);
        break;
    default:                            /* XVC_CMD_BOOTLOADER */
        reply(rd32(p) == XVC_BOOT_KEY ? XVC_OK : XVC_ERR_PARAM, 0, 0);
        break;
    }
}

void xvc_core_rx(const uint8_t *b, uint32_t n)
{
    X.rx_ms = ms_now();
    if (X.st == ST_REPLY)
        return;                         /* not reached: the endpoint is at NAK */

    if (X.st == ST_HDR) {
        if (n < XVC_HDR_LEN || b[0] != XVC_REQ_MAGIC || b[6] || b[7]) {
            if (!X.resync) {            /* one error reply, then quiet until a good header */
                X.resync = 1;
                X.cmd = 0;
                X.seq = 0;
                reply(XVC_ERR_FRAME, 0, 0);
            }
            return;
        }
        X.resync = 0;
        X.cmd = b[1];
        X.seq = (uint16_t)(b[2] | (b[3] << 8));
        X.len = (uint32_t)(b[4] | (b[5] << 8));
        X.got = 0;
        X.status = check_header();
        X.st = ST_PAYLOAD;
        b += XVC_HDR_LEN;
        n -= XVC_HDR_LEN;
    }

    while (n && X.got < X.len) {
        uint32_t o = X.got, k = min_u32(n, X.len - X.got);
        uint8_t *d = 0;                 /* rejected request: payload is dropped */
        if (X.status == XVC_OK) {
            if (o < 4u) {
                d = X.small + o;
                k = min_u32(k, 4u - o);
            } else if ((o -= 4u) < X.nbytes) {
                d = TMS_VEC + o;
                k = min_u32(k, X.nbytes - o);
            } else {
                d = TDI_VEC + (o - X.nbytes);
            }
            memcpy(d, b, k);
        }
        X.got += k;
        b += k;
        n -= k;
        if (X.got == 4u && X.cmd == XVC_CMD_SHIFT && X.status == XVC_OK)
            shift_begin();
    }
    if (X.got == X.len)
        execute();
}

/* ---- shift engine -------------------------------------------------------- */

void xvc_core_step(void)
{
    if (X.st == ST_PAYLOAD && ms_now() - X.rx_ms >= RX_TIMEOUT_MS) {
        xvc_core_reset();
        return;
    }
    if (!X.shifting || X.pos == X.nbits)
        return;
    if (!X.enabled) {                   /* the firmware took the pins away meanwhile */
        if (X.tx_off == 0u) {
            X.shifting = 0;
            X.status = XVC_ERR_DISABLED;
            if (X.st == ST_REPLY)
                reply(XVC_ERR_DISABLED, 0, 0);
        } else {
            xvc_core_reset();           /* too late for an error: the host times out */
        }
        return;
    }

    uint32_t tdi_got = X.got > 4u + X.nbytes ? X.got - 4u - X.nbytes : 0u;
    uint32_t avail = min_u32(X.nbits, 8u * tdi_got);
    uint32_t pos = X.pos, i = pos >> 3;
    if (pos == avail)
        return;
    X.act_ms = ms_now();

    if ((pos & 7u) == 0u && jio_spi_ok()) {
        uint32_t lim = min_u32((avail - pos) >> 3, jio_byte_budget()), k = 0;
        while (k < lim && TMS_VEC[i + k] == 0u)
            k++;
        if (k) {
            jio_shift_bytes(TDI_VEC + i, k);
            X.pos = pos + 8u * k;
            goto done;
        }
    }

    uint32_t budget = jio_bit_budget();
    do {
        i = pos >> 3;
        uint32_t s = pos & 7u;
        uint32_t k = min_u32(min_u32(8u - s, avail - pos), budget);
        uint32_t m = ((1u << k) - 1u) << s;
        uint32_t r = jio_shift_bits((uint32_t)TMS_VEC[i] >> s, (uint32_t)TDI_VEC[i] >> s, k);
        TDI_VEC[i] = (uint8_t)((TDI_VEC[i] & ~m) | (r << s));
        pos += k;
        budget -= k;
    } while (budget && pos < avail &&
             !((pos & 7u) == 0u && avail - pos >= 8u && TMS_VEC[pos >> 3] == 0u && jio_spi_ok()));
    X.pos = pos;

done:
    if (X.pos == X.nbits && (X.nbits & 7u))
        TDI_VEC[X.nbytes - 1u] &= (uint8_t)((1u << (X.nbits & 7u)) - 1u);
}

/* ---- reply --------------------------------------------------------------- */

uint32_t xvc_core_tx(uint8_t *pkt)
{
    if (X.st != ST_REPLY && !X.shifting)
        return 0;
    uint32_t total = XVC_HDR_LEN + X.tx_len;
    uint32_t ready = X.shifting && X.pos < X.nbits ? XVC_HDR_LEN + (X.pos >> 3) : total;
    uint32_t n = min_u32(total - X.tx_off, XVC_EP_SIZE);
    if (ready - X.tx_off < n)
        return 0;                       /* only full packets, except the last one */

    uint32_t h = 0;
    if (X.tx_off == 0u) {
        pkt[0] = XVC_REPLY_MAGIC;
        pkt[1] = X.cmd;
        pkt[2] = LO16(X.seq);
        pkt[3] = HI16(X.seq);
        pkt[4] = LO16(X.tx_len);
        pkt[5] = HI16(X.tx_len);
        pkt[6] = X.status;
        pkt[7] = 0;
        h = XVC_HDR_LEN;
    }
    if (n > h)
        memcpy(pkt + h, X.tx + X.tx_off + h - XVC_HDR_LEN, n - h);
    X.tx_off += n;
    if (X.tx_off == total) {
        if (X.cmd == XVC_CMD_BOOTLOADER && X.status == XVC_OK) {
            X.bl = 1;
            X.bl_ms = ms_now() + 20u;
        }
        X.shifting = 0;
        X.st = ST_HDR;
    }
    return n;
}
