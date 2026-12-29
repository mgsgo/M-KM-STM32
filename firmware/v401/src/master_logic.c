/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * master_logic.c - MASTER role: target selection, routing of host frames,
 * SLAVE link supervision, status record (docs/spec/05).
 */
#include <stdint.h>

#include "wire_protocol.h"
#include "board_pins.h"
#include "master_logic.h"

static struct ml_slave *slave_of(struct master_state *m, unsigned n)
{
    return &m->slave[n - 1u];
}

void ml_init(struct master_state *m)
{
    unsigned i;

    m->target = KM_TARGET_PC_A;
    m->flags = 0u;
    m->reject_time = 0u;
    m->last_host = 0u;
    for (i = 0; i < KM_SLAVE_COUNT; i++) {
        m->slave[i].heard = 0u;
        m->slave[i].flags = 0u;
        m->slave[i].leds = 0u;
        m->slave[i].version = 0u;
        m->slave[i].last_report = 0u;
    }
    m->status_request = 0u;
    m->seen_flags = 0u;
    m->seen_target = KM_TARGET_PC_A;
    m->last_status_period = 0u;
    m->last_beat = 0u;
    m->boot_pending = 0u;
    m->boot_time = 0u;
    m->traffic_seen = 0u;
    m->traffic_time = 0u;
}

void ml_all_up_everywhere(void)
{
    unsigned n;
    for (n = 1u; n <= KM_SLAVE_COUNT; n++)
        (void)ml_io_uart_frame(n, KM_T_ALL_UP, 0, 0u);
}

int ml_slave_ready(const struct master_state *m, unsigned n)
{
    const struct ml_slave *s;

    if (n < 1u || n > KM_SLAVE_COUNT)
        return 0;
    s = &m->slave[n - 1u];
    return s->heard && (s->flags & KM_SF_ENUMERATED) != 0u;
}

int ml_target_change(struct master_state *m, uint32_t now, unsigned t,
                     enum ml_origin origin)
{
    if (t > KM_TARGET_MAX)
        return 0;

    if (t != KM_TARGET_PC_A && !ml_slave_ready(m, t)) {
        m->flags |= KM_MF_REJECTED;
        m->reject_time = now;
        m->status_request = 1u;
        return 0;
    }

    m->flags &= (uint8_t)~KM_MF_REJECTED;
    if (t != m->target) {
        if (m->target != KM_TARGET_PC_A)
            (void)ml_io_uart_frame(m->target, KM_T_ALL_UP, 0, 0u);
        m->target = (uint8_t)t;
    }
    m->flags &= (uint8_t)~(KM_MF_BY_BUTTON | KM_MF_BY_SLAVE_PC);
    if (origin == ML_ORIGIN_PANEL)
        m->flags |= KM_MF_BY_BUTTON;
    else if (origin == ML_ORIGIN_REMOTE_PC)
        m->flags |= KM_MF_BY_SLAVE_PC;
    m->status_request = 1u;
    return 1;
}

void ml_host_frame(struct master_state *m, uint32_t now, uint8_t type,
                   const uint8_t *payload, uint8_t len)
{
    unsigned n;

    m->flags |= KM_MF_HOST_ALIVE;
    m->last_host = now;

    switch (type) {
    case KM_T_KBD_REPORT:
    case KM_T_MOUSE_REPORT:
    case KM_T_CONSUMER_REPORT:
        /* Forwarded as received, any length; the SLAVE checks lengths. */
        if (m->target != KM_TARGET_PC_A && slave_of(m, m->target)->heard) {
            (void)ml_io_uart_frame(m->target, type, payload, len);
            m->traffic_seen = 1u;
            m->traffic_time = now;
        }
        break;

    case KM_T_ALL_UP:
        ml_all_up_everywhere();
        break;

    case KM_T_STATUS_POLL:
        m->status_request = 1u;
        break;

    case KM_T_TARGET_SET:
        if (len >= KM_LEN_TARGET_SET)
            (void)ml_target_change(m, now, payload[0], ML_ORIGIN_HOST);
        break;

    case KM_T_MASTER_TO_BOOT:
        /* Separate pending flag (no "time 0 = none" sentinel). A repeated
         * command keeps the first schedule. */
        if (!m->boot_pending) {
            m->boot_pending = 1u;
            m->boot_time = now;
        }
        break;

    case KM_T_SLAVE_TO_BOOT_FWD:
        n = (len >= 1u) ? payload[0] : 1u;
        if (n >= 1u && n <= KM_SLAVE_COUNT) {
            if (m->target == n)
                (void)ml_target_change(m, now, KM_TARGET_PC_A, ML_ORIGIN_HOST);
            /* Queued even if the SLAVE is not heard (TX may be gated). */
            (void)ml_io_uart_frame(n, KM_T_SLAVE_TO_BOOT, 0, 0u);
        }
        break;

    default:
        break;   /* unknown: host activity only */
    }
}

void ml_slave_frame(struct master_state *m, uint32_t now, unsigned n,
                    uint8_t type, const uint8_t *payload, uint8_t len)
{
    struct ml_slave *s = slave_of(m, n);

    if (type == KM_T_SLAVE_REPORT && len >= KM_LEN_SLAVE_REPORT) {
        uint8_t flags = payload[KM_SLAVE_REPORT_OFF_FLAGS];
        uint8_t leds = payload[KM_SLAVE_REPORT_OFF_LEDS];

        if (flags != s->flags || leds != s->leds)
            m->status_request = 1u;
        s->flags = flags;
        s->leds = leds;
        s->version = km_get_le16(&payload[KM_SLAVE_REPORT_OFF_VERSION]);
        s->last_report = now;
        if (!s->heard) {
            s->heard = 1u;
            ml_io_tx_gate(n, 1);
            m->status_request = 1u;
        }
    } else if (type == KM_T_BACK_TO_PC_A) {
        if (m->target == n) {
            ml_all_up_everywhere();
            (void)ml_target_change(m, now, KM_TARGET_PC_A, ML_ORIGIN_REMOTE_PC);
        }
    }
    /* Anything else is ignored and is not link activity. */
}

void ml_button(struct master_state *m, uint32_t now, unsigned which)
{
    if (which == 0u) {
        ml_all_up_everywhere();
        (void)ml_target_change(m, now, KM_TARGET_PC_A, ML_ORIGIN_PANEL);
    } else {
        (void)ml_target_change(m, now, which, ML_ORIGIN_PANEL);
    }
}

void ml_tick(struct master_state *m, uint32_t now)
{
    unsigned n;

    /* Host watchdog */
    if ((m->flags & KM_MF_HOST_ALIVE) != 0u &&
        (uint32_t)(now - m->last_host) >= KM_HOST_SILENCE_TIMEOUT_MS) {
        m->flags &= (uint8_t)~KM_MF_HOST_ALIVE;
        ml_all_up_everywhere();
        (void)ml_target_change(m, now, KM_TARGET_PC_A, ML_ORIGIN_HOST);
    }

    /* SLAVE watchdogs */
    for (n = 1u; n <= KM_SLAVE_COUNT; n++) {
        struct ml_slave *s = slave_of(m, n);
        if (s->heard && (uint32_t)(now - s->last_report) >= KM_LINK_SILENCE_MS) {
            s->heard = 0u;
            s->flags = 0u;              /* LEDs and version are kept */
            ml_io_tx_gate(n, 0);
            m->status_request = 1u;
            if (m->target == n)
                (void)ml_target_change(m, now, KM_TARGET_PC_A, ML_ORIGIN_HOST);
        }
    }

    /* LINK_BEAT to every SLAVE (queued even while its TX is gated) */
    if ((uint32_t)(now - m->last_beat) >= KM_LINK_BEAT_PERIOD_MS) {
        m->last_beat = now;
        for (n = 1u; n <= KM_SLAVE_COUNT; n++) {
            uint8_t beat = (m->target == n) ? KM_LINK_BEAT_IS_TARGET : 0u;
            (void)ml_io_uart_frame(n, KM_T_LINK_BEAT, &beat, 1u);
        }
    }

    /* Status requests: on change of flags/target, and every 100 ms */
    if (m->flags != m->seen_flags || m->target != m->seen_target) {
        m->seen_flags = m->flags;
        m->seen_target = m->target;
        m->status_request = 1u;
    }
    if ((uint32_t)(now - m->last_status_period) >= KM_MASTER_REPORT_PERIOD_MS) {
        m->last_status_period = now;
        m->status_request = 1u;
    }
}

void ml_build_status(const struct master_state *m, uint8_t rec[KM_STATUS_SIZE],
                     uint16_t version)
{
    unsigned n;

    km_status_set_head(rec, m->flags, m->target, version);
    for (n = 1u; n <= KM_SLAVE_COUNT; n++) {
        const struct ml_slave *s = &m->slave[n - 1u];
        uint8_t state = s->heard ? (uint8_t)(s->flags | KM_SS_HEARD) : 0u;
        km_status_set_slave(rec, n, state, s->leds, s->version);
    }
}

int ml_led_lit(const struct master_state *m, uint32_t now)
{
    unsigned n;
    int any_heard = 0;

    if ((m->flags & KM_MF_REJECTED) != 0u &&
        (uint32_t)(now - m->reject_time) < KM_REJECT_FLASH_MS)
        return ((now / KM_REJECT_FLASH_HALF_MS) & 1u) != 0u;

    if (m->target != KM_TARGET_PC_A)
        return !(m->traffic_seen &&
                 (uint32_t)(now - m->traffic_time) < KM_TRAFFIC_LED_MS);

    for (n = 0; n < KM_SLAVE_COUNT; n++)
        any_heard |= m->slave[n].heard;
    if (!any_heard)
        return ((now / KM_LED_SLOW_HALF_MS) & 1u) != 0u;

    return 0;
}

int ml_boot_due(const struct master_state *m, uint32_t now)
{
    return m->boot_pending &&
           (uint32_t)(now - m->boot_time) >= KM_BOOT_ENTRY_DELAY_MS;
}
