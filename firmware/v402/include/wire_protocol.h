/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * wire_protocol.h - framing, CRC-8, message types, flag bits and record
 * layouts used on all three links (host <-> MASTER over USB bulk,
 * MASTER <-> SLAVE over UART).
 *
 * Source: docs/spec/04-wire-protocol.md.
 *
 * Header-only, freestanding C99 (needs only <stdint.h>, <stddef.h>). Usable
 * on the MCU and in host programs/tests. No tables, no globals: every
 * function is static inline.
 *
 * Frame:  A5 | TYPE | LEN (0..16) | PAYLOAD[LEN] | CRC
 * CRC-8:  generator polynomial 0x07, start value 0x00, MSB first, no
 *         reflection, no final XOR; covers TYPE, LEN and PAYLOAD but not the
 *         start byte. Check value for "123456789": 0xF4.
 * Multi-byte fields are little-endian.
 *
 * KM_STATUS_* describe the 16-byte status record (MASTER_REPORT payload);
 * KM_SLAVE_REPORT_* describe the 4-byte SLAVE_REPORT payload.
 */
#ifndef KM_WIRE_PROTOCOL_H
#define KM_WIRE_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

/* ---- Frame constants --------------------------------------------------- */
#define KM_FRAME_START        0xA5u
#define KM_FRAME_MAX_PAYLOAD  16u
#define KM_FRAME_OVERHEAD     4u     /* START + TYPE + LEN + CRC */
#define KM_FRAME_MAX_SIZE     (KM_FRAME_MAX_PAYLOAD + KM_FRAME_OVERHEAD) /* 20 */

/* ---- Message types (neutral spec names) -------------------------------- */
/* types < 0x80: host -> MASTER, or MASTER -> SLAVE */
#define KM_T_KBD_REPORT        0x01u /* H->M->target S, LEN 8 */
#define KM_T_MOUSE_REPORT      0x02u /* H->M->target S, LEN 7 */
#define KM_T_ALL_UP            0x03u /* H->M->every S; M->S, LEN 0 */
#define KM_T_LINK_BEAT         0x04u /* M->every S, LEN 1 */
#define KM_T_CONSUMER_REPORT   0x05u /* H->M->target S, LEN 2 */
#define KM_T_STATUS_POLL       0x10u /* H->M, LEN 0, also host keep-alive */
#define KM_T_MASTER_TO_BOOT    0x11u /* H->M, LEN 0 */
#define KM_T_SLAVE_TO_BOOT_FWD 0x12u /* H->M, LEN 0 (=SLAVE1) or 1 */
#define KM_T_TARGET_SET        0x13u /* H->M, LEN 1 */
#define KM_T_SLAVE_TO_BOOT     0x20u /* M->S, LEN 0 */
/* types >= 0x80: SLAVE -> MASTER, or MASTER -> host */
#define KM_T_SLAVE_REPORT      0x81u /* S->M, LEN 4 */
#define KM_T_MASTER_REPORT     0x82u /* M->H, LEN 16 */
#define KM_T_BACK_TO_PC_A      0x83u /* S->M, LEN 0 */

/* Boundary: types >= this travel "upstream" (toward the host). */
#define KM_T_UPSTREAM_MIN      0x80u

/* Minimum payload lengths a receiver requires before using a frame. */
#define KM_LEN_KBD_REPORT      8u
#define KM_LEN_MOUSE_REPORT    7u
#define KM_LEN_LINK_BEAT       1u
#define KM_LEN_CONSUMER_REPORT 2u
#define KM_LEN_TARGET_SET      1u
#define KM_LEN_SLAVE_REPORT    4u
#define KM_LEN_MASTER_REPORT   16u

/* ---- KBD_REPORT payload (HID boot keyboard report) --------------------- */
#define KM_KBD_OFF_MODIFIERS   0u
#define KM_KBD_OFF_RESERVED    1u
#define KM_KBD_OFF_KEYS        2u
#define KM_KBD_KEY_SLOTS       6u
#define KM_KBD_MOD_LCTRL       0x01u
#define KM_KBD_MOD_LSHIFT      0x02u
#define KM_KBD_MOD_LALT        0x04u
#define KM_KBD_MOD_LGUI        0x08u
#define KM_KBD_MOD_RCTRL       0x10u
#define KM_KBD_MOD_RSHIFT      0x20u
#define KM_KBD_MOD_RALT        0x40u
#define KM_KBD_MOD_RGUI        0x80u

/* ---- MOUSE_REPORT payload ---------------------------------------------- */
#define KM_MOUSE_OFF_BUTTONS   0u   /* uint8 */
#define KM_MOUSE_OFF_DX        1u   /* int16 LE, positive = right */
#define KM_MOUSE_OFF_DY        3u   /* int16 LE, positive = down */
#define KM_MOUSE_OFF_WHEEL     5u   /* int8, positive = away from user */
#define KM_MOUSE_OFF_PAN       6u   /* int8, positive = right */
#define KM_MOUSE_BTN_LEFT      0x01u
#define KM_MOUSE_BTN_RIGHT     0x02u
#define KM_MOUSE_BTN_MIDDLE    0x04u
#define KM_MOUSE_BTN_BACK      0x08u
#define KM_MOUSE_BTN_FORWARD   0x10u
#define KM_MOUSE_XY_LIMIT      32767   /* senders clamp to +-this */
#define KM_MOUSE_WHEEL_LIMIT   127     /* senders clamp to +-this */

/* ---- CONSUMER_REPORT payload ------------------------------------------- */
#define KM_CONSUMER_USAGE_MAX  0x03FFu  /* uint16 LE, 0 = released */

/* ---- LINK_BEAT payload -------------------------------------------------- */
#define KM_LINK_BEAT_IS_TARGET 0x01u

/* ---- Target values ------------------------------------------------------ */
#define KM_TARGET_PC_A         0u
#define KM_TARGET_MAX          3u      /* SLAVE 1..3 */
#define KM_SLAVE_COUNT         3u

/* ---- Master flags (status record byte 0) ------------------------------- */
#define KM_MF_BY_BUTTON        0x01u
#define KM_MF_UNUSED_02        0x02u   /* always 0 */
#define KM_MF_HOST_ALIVE       0x04u
#define KM_MF_REJECTED         0x08u
#define KM_MF_BY_SLAVE_PC      0x10u

/* ---- Slave flags (SLAVE_REPORT byte 0, low bits of per-SLAVE state) ---- */
#define KM_SF_ENUMERATED       0x01u
#define KM_SF_SUSPENDED        0x02u
#define KM_SF_MASTER_SEEN      0x04u

/* Per-SLAVE state byte in the status record: (slave flags | S_HEARD) when
 * the MASTER hears that SLAVE, else 0. Ready = both bits of READY_MASK. */
#define KM_SS_HEARD            0x80u
#define KM_SS_READY_MASK       (KM_SS_HEARD | KM_SF_ENUMERATED)  /* 0x81 */

/* ---- Keyboard LED byte (HID LED output report) -------------------------- */
#define KM_LED_NUMLOCK         0x01u
#define KM_LED_CAPSLOCK        0x02u
#define KM_LED_SCROLLLOCK      0x04u
#define KM_LED_COMPOSE         0x08u
#define KM_LED_KANA            0x10u

/* ---- Status record (MASTER_REPORT payload), 16 bytes ------------------- */
#define KM_STATUS_SIZE             16u
#define KM_STATUS_OFF_FLAGS        0u   /* 1 byte, master flags */
#define KM_STATUS_OFF_TARGET       1u   /* 1 byte, 0 = PC A, 1..3 */
#define KM_STATUS_OFF_VERSION      2u   /* 2 bytes LE, MASTER version */
#define KM_STATUS_OFF_SLAVES       4u   /* first per-SLAVE block */
#define KM_STATUS_SLAVE_BLOCK_SIZE 4u
/* Inside a per-SLAVE block: */
#define KM_STATUS_SLV_OFF_STATE    0u   /* 1 byte, see KM_SS_* */
#define KM_STATUS_SLV_OFF_LEDS     1u   /* 1 byte, PC keyboard LEDs */
#define KM_STATUS_SLV_OFF_VERSION  2u   /* 2 bytes LE, SLAVE version */
/* Offset of the block of SLAVE n (n = 1..3): 4, 8, 12. */
#define KM_STATUS_SLAVE_OFF(n) \
    (KM_STATUS_OFF_SLAVES + ((unsigned)(n) - 1u) * KM_STATUS_SLAVE_BLOCK_SIZE)

/* ---- SLAVE_REPORT payload, 4 bytes -------------------------------------- */
#define KM_SLAVE_REPORT_SIZE        4u
#define KM_SLAVE_REPORT_OFF_FLAGS   0u  /* slave flags */
#define KM_SLAVE_REPORT_OFF_LEDS    1u  /* PC keyboard LED byte */
#define KM_SLAVE_REPORT_OFF_VERSION 2u  /* 2 bytes LE */

/* ---- Timing constants shared by both ends (spec 04 section 8), ms ------ */
#define KM_LINK_BAUD                1000000ul
#define KM_LINK_BEAT_PERIOD_MS      100u
#define KM_SLAVE_REPORT_PERIOD_MS   100u   /* while linked */
#define KM_SLAVE_PROBE_PERIOD_MS    500u   /* while not linked */
#define KM_LINK_SILENCE_MS          500u   /* both directions */
#define KM_HOST_KEEPALIVE_MS        100u   /* STATUS_POLL period */
#define KM_HOST_SILENCE_TIMEOUT_MS  500u   /* in the MASTER */
#define KM_MASTER_REPORT_PERIOD_MS  100u
#define KM_HOST_NO_REPORT_TIMEOUT_MS 2000u /* host side */

/* ---- Little-endian helpers --------------------------------------------- */
static inline uint16_t km_get_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline void km_put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)(v >> 8);
}

/* ---- CRC-8 ------------------------------------------------------------- */
/* One byte step, computed bitwise (no table, keeps the header table-free). */
static inline uint8_t km_crc8_step(uint8_t crc, uint8_t byte)
{
    unsigned v = (unsigned)(crc ^ byte);
    unsigned i;
    for (i = 0; i < 8u; i++)
        v = (v & 0x80u) ? ((v << 1) ^ 0x07u) : (v << 1);
    return (uint8_t)(v & 0xFFu);
}

static inline uint8_t km_frame_crc(uint8_t crc, const uint8_t *data, size_t len)
{
    const uint8_t *end = data + len;

    while (data != end)
        crc = km_crc8_step(crc, *data++);
    return crc;
}

/* ---- Frame encoder ----------------------------------------------------- */
/* Writes one frame into out (room for KM_FRAME_MAX_SIZE bytes is always
 * enough). A payload longer than 16 bytes is truncated to 16 (spec rule:
 * a sender never emits LEN > 16). body may be NULL when body_len == 0.
 * Returns the number of bytes written (4..20). */
static inline size_t km_frame_encode(uint8_t *out, uint8_t type,
                                     const uint8_t *body, size_t body_len)
{
    size_t n = (body_len < KM_FRAME_MAX_PAYLOAD) ? body_len : KM_FRAME_MAX_PAYLOAD;
    size_t k;

    out[0] = (uint8_t)KM_FRAME_START;
    out[1] = type;
    out[2] = (uint8_t)n;
    for (k = 0; k < n; k++)
        out[3u + k] = body[k];
    /* CRC over TYPE, LEN and the payload just copied */
    out[3u + n] = km_frame_crc(0u, &out[1], n + 2u);
    return n + KM_FRAME_OVERHEAD;
}

/* ---- Incremental parser ------------------------------------------------ */
enum km_parse_state {
    KM_PS_IDLE = 0,  /* hunting for START */
    KM_PS_TYPE,      /* next byte is TYPE (even if 0xA5) */
    KM_PS_LEN,
    KM_PS_DATA,
    KM_PS_CRC
};

struct km_parser {
    uint8_t state;   /* enum km_parse_state */
    uint8_t type;    /* valid after km_parser_feed() returned 1 */
    uint8_t len;     /* valid after km_parser_feed() returned 1 */
    uint8_t count;   /* payload bytes stored so far */
    uint8_t crc;     /* running CRC over TYPE, LEN, PAYLOAD */
    uint8_t payload[KM_FRAME_MAX_PAYLOAD];
};

static inline void km_parser_init(struct km_parser *p)
{
    p->state = (uint8_t)KM_PS_IDLE;
    p->type = 0u;
    p->len = 0u;
    p->count = 0u;
    p->crc = 0u;
}

/* Feed one received byte. Returns 1 when this byte completes a frame with a
 * correct CRC; p->type, p->len and p->payload[0..len-1] then describe it and
 * stay valid until the next call. Returns 0 otherwise.
 *
 * Resync rules (spec 04 section 2):
 *  - the byte after START is always TYPE, even 0xA5;
 *  - LEN > 16: if LEN == 0xA5 it is taken as a new START (next byte = TYPE),
 *    otherwise back to hunting;
 *  - a bad CRC drops the frame silently and the CRC byte is NOT re-examined
 *    as a START;
 *  - no inter-byte timeout. */
static inline int km_parser_feed(struct km_parser *p, uint8_t b)
{
    switch (p->state) {
    case KM_PS_IDLE:
        if (b == KM_FRAME_START)
            p->state = (uint8_t)KM_PS_TYPE;
        return 0;
    case KM_PS_TYPE:
        p->type = b;
        p->crc = km_crc8_step(0u, b);
        p->state = (uint8_t)KM_PS_LEN;
        return 0;
    case KM_PS_LEN:
        if (b > KM_FRAME_MAX_PAYLOAD) {
            p->state = (uint8_t)((b == KM_FRAME_START) ? KM_PS_TYPE : KM_PS_IDLE);
            return 0;
        }
        p->len = b;
        p->count = 0u;
        p->crc = km_crc8_step(p->crc, b);
        p->state = (uint8_t)((b > 0u) ? KM_PS_DATA : KM_PS_CRC);
        return 0;
    case KM_PS_DATA:
        p->payload[p->count++] = b;
        p->crc = km_crc8_step(p->crc, b);
        if (p->count >= p->len)
            p->state = (uint8_t)KM_PS_CRC;
        return 0;
    case KM_PS_CRC:
    default:
        p->state = (uint8_t)KM_PS_IDLE;
        return (b == p->crc) ? 1 : 0;
    }
}

/* ---- Record helpers ---------------------------------------------------- */
/* Build a SLAVE_REPORT payload (4 bytes). */
static inline void km_slave_report_build(uint8_t out[KM_SLAVE_REPORT_SIZE],
                                         uint8_t flags, uint8_t leds,
                                         uint16_t version)
{
    out[KM_SLAVE_REPORT_OFF_FLAGS] = flags;
    out[KM_SLAVE_REPORT_OFF_LEDS] = leds;
    km_put_le16(&out[KM_SLAVE_REPORT_OFF_VERSION], version);
}

/* Fill the fixed head of a status record (flags, target, MASTER version). */
static inline void km_status_set_head(uint8_t rec[KM_STATUS_SIZE],
                                      uint8_t mflags, uint8_t target,
                                      uint16_t version)
{
    rec[KM_STATUS_OFF_FLAGS] = mflags;
    rec[KM_STATUS_OFF_TARGET] = target;
    km_put_le16(&rec[KM_STATUS_OFF_VERSION], version);
}

/* Fill the block of SLAVE n (1..3) in a status record. */
static inline void km_status_set_slave(uint8_t rec[KM_STATUS_SIZE], unsigned n,
                                       uint8_t state, uint8_t leds,
                                       uint16_t version)
{
    uint8_t *chunk_no = &rec[KM_STATUS_SLAVE_OFF(n)];
    chunk_no[KM_STATUS_SLV_OFF_STATE] = state;
    chunk_no[KM_STATUS_SLV_OFF_LEDS] = leds;
    km_put_le16(&chunk_no[KM_STATUS_SLV_OFF_VERSION], version);
}

/* A SLAVE is ready when its state byte has S_HEARD and S_ENUMERATED. */
static inline int km_slave_state_ready(uint8_t state)
{
    return (state & KM_SS_READY_MASK) == KM_SS_READY_MASK;
}

#endif /* KM_WIRE_PROTOCOL_H */
