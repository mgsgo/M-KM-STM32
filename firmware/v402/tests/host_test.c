/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * host_test.c - host-side unit test of the hardware independent firmware
 * modules (master_logic.c, hid_queue.c, serial_no.c) against the samples in
 * docs/spec/11-test-vectors.md and the rules of docs/spec/05 and 06.
 *
 * Build and run: make -C tests   (needs a host C compiler)
 * Exit code 0 = all checks passed.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "wire_protocol.h"
#include "master_logic.h"
#include "hid_queue.h"
#include "serial_no.h"

#define SPEC_VERSION 0x0301u   /* version used by the spec samples */

static unsigned g_checks, g_fail;

static void check(int ok, const char *what, int line)
{
    g_checks++;
    if (!ok) {
        g_fail++;
        printf("FAIL line %d: %s\n", line, what);
    }
}
#define CHECK(x) check((x) ? 1 : 0, #x, __LINE__)

static int hex_eq(const uint8_t *b, size_t n, const char *hex)
{
    size_t i = 0;
    unsigned v;
    int used;
    while (*hex) {
        if (sscanf(hex, "%2x%n", &v, &used) != 1)
            return 0;
        if (i >= n || b[i] != (uint8_t)v)
            return 0;
        i++;
        hex += used;
        while (*hex == ' ')
            hex++;
    }
    return i == n;
}

/* ------------------------------------------------------------------ */
/* master_logic hooks: record the UART frames                          */
/* ------------------------------------------------------------------ */
struct sent { unsigned n; uint8_t type; uint8_t len; uint8_t p[16]; };
static struct sent g_sent[256];
static unsigned g_nsent;
static int g_gate[4];

int ml_io_uart_frame(unsigned n, uint8_t type, const uint8_t *payload,
                     unsigned len)
{
    if (g_nsent < 256u) {
        struct sent *s = &g_sent[g_nsent++];
        s->n = n;
        s->type = type;
        s->len = (uint8_t)len;
        if (len)
            memcpy(s->p, payload, len > 16 ? 16 : len);
    }
    return 1;
}

void ml_io_tx_gate(unsigned n, int on)
{
    g_gate[n] = on;
}

static unsigned count_sent(unsigned n, uint8_t type)
{
    unsigned i, c = 0;
    for (i = 0; i < g_nsent; i++)
        c += (g_sent[i].n == n && g_sent[i].type == type);
    return c;
}

static void slave_report(struct master_state *m, uint32_t now, unsigned n,
                         uint8_t flags, uint8_t leds)
{
    uint8_t p[4];
    km_slave_report_build(p, flags, leds, SPEC_VERSION);
    ml_slave_frame(m, now, n, KM_T_SLAVE_REPORT, p, 4);
}

static void expect_status(const struct master_state *m, const char *payload,
                          const char *frame, int line)
{
    uint8_t rec[16], fr[20];
    size_t n;
    ml_build_status(m, rec, SPEC_VERSION);
    check(hex_eq(rec, 16, payload), payload, line);
    n = km_frame_encode(fr, KM_T_MASTER_REPORT, rec, 16);
    check(n == 20 && hex_eq(fr, n, frame), frame, line);
}

static void test_status_samples(void)
{
    struct master_state m;
    uint8_t t;

    /* 1: host alive, target PC A, no SLAVE heard */
    ml_init(&m);
    ml_host_frame(&m, 10, KM_T_STATUS_POLL, 0, 0);
    expect_status(&m, "04 00 01 03 00 00 00 00 00 00 00 00 00 00 00 00",
                  "A5 82 10 04 00 01 03 00 00 00 00 00 00 00 00 00 00 00 00 89",
                  __LINE__);

    /* 2: target SLAVE1 by button, SLAVE1 ready (Num+Caps), SLAVE3 heard,
     *    not enumerated */
    ml_init(&m);
    ml_host_frame(&m, 10, KM_T_STATUS_POLL, 0, 0);
    slave_report(&m, 10, 1, 0x05, 0x03);
    slave_report(&m, 10, 3, 0x04, 0x00);
    CHECK(g_gate[1] == 1 && g_gate[3] == 1);
    ml_button(&m, 20, 1);
    CHECK(m.target == 1);
    expect_status(&m, "05 01 01 03 85 03 01 03 00 00 00 00 84 00 01 03",
                  "A5 82 10 05 01 01 03 85 03 01 03 00 00 00 00 84 00 01 03 ED",
                  __LINE__);

    /* 3: rejected request for SLAVE2, target stays PC A */
    ml_init(&m);
    ml_host_frame(&m, 10, KM_T_STATUS_POLL, 0, 0);
    slave_report(&m, 10, 1, 0x05, 0x00);
    t = 2;
    ml_host_frame(&m, 20, KM_T_TARGET_SET, &t, 1);
    CHECK(m.target == 0);
    expect_status(&m, "0C 00 01 03 85 00 01 03 00 00 00 00 00 00 00 00",
                  "A5 82 10 0C 00 01 03 85 00 01 03 00 00 00 00 00 00 00 00 1E",
                  __LINE__);

    /* 4: SLAVE1 PC asked for PC A */
    ml_init(&m);
    ml_host_frame(&m, 10, KM_T_STATUS_POLL, 0, 0);
    slave_report(&m, 10, 1, 0x05, 0x00);
    t = 1;
    ml_host_frame(&m, 20, KM_T_TARGET_SET, &t, 1);
    CHECK(m.target == 1);
    g_nsent = 0;
    ml_slave_frame(&m, 30, 1, KM_T_BACK_TO_PC_A, 0, 0);
    CHECK(m.target == 0);
    CHECK(count_sent(1, KM_T_ALL_UP) >= 1 && count_sent(2, KM_T_ALL_UP) == 1 &&
          count_sent(3, KM_T_ALL_UP) == 1);
    expect_status(&m, "14 00 01 03 85 00 01 03 00 00 00 00 00 00 00 00",
                  "A5 82 10 14 00 01 03 85 00 01 03 00 00 00 00 00 00 00 00 2E",
                  __LINE__);

    /* 5: SLAVE1 ready but its PC suspended */
    ml_init(&m);
    ml_host_frame(&m, 10, KM_T_STATUS_POLL, 0, 0);
    slave_report(&m, 10, 1, 0x07, 0x00);
    expect_status(&m, "04 00 01 03 87 00 01 03 00 00 00 00 00 00 00 00",
                  "A5 82 10 04 00 01 03 87 00 01 03 00 00 00 00 00 00 00 00 B4",
                  __LINE__);
}

static void test_master_rules(void)
{
    struct master_state m;
    uint8_t kb_reports[8] = { 0, 0, 4, 0, 0, 0, 0, 0 };
    uint8_t t;
    uint32_t now;

    ml_init(&m);
    g_nsent = 0;

    /* reports are dropped while the target is PC A */
    ml_host_frame(&m, 1, KM_T_KBD_REPORT, kb_reports, 8);
    CHECK(g_nsent == 0);

    /* not-ready SLAVE: rejected, LED flashes, flags unchanged */
    ml_button(&m, 5, 2);
    CHECK(m.target == 0 && (m.flags & KM_MF_REJECTED) && !(m.flags & KM_MF_BY_BUTTON));
    CHECK(ml_led_lit(&m, 50) == 1 && ml_led_lit(&m, 100) == 0);

    /* SLAVE2 becomes ready; host selects it; reports go to UART 2 */
    slave_report(&m, 10, 2, 0x05, 0x02);
    t = 2;
    ml_host_frame(&m, 11, KM_T_TARGET_SET, &t, 1);
    CHECK(m.target == 2 && !(m.flags & KM_MF_REJECTED));
    CHECK(!(m.flags & KM_MF_BY_BUTTON) && !(m.flags & KM_MF_BY_SLAVE_PC));
    g_nsent = 0;
    ml_host_frame(&m, 12, KM_T_KBD_REPORT, kb_reports, 8);
    CHECK(g_nsent == 1 && g_sent[0].n == 2 && g_sent[0].type == KM_T_KBD_REPORT &&
          g_sent[0].len == 8);
    CHECK(ml_led_lit(&m, 20) == 0 && ml_led_lit(&m, 32) == 1);

    /* BACK_TO_PC_A from a SLAVE that is not the target is ignored */
    ml_slave_frame(&m, 13, 1, KM_T_BACK_TO_PC_A, 0, 0);
    CHECK(m.target == 2);

    /* a short SLAVE_REPORT does not refresh the link */
    {
        uint8_t p[3] = { 5, 2, 1 };
        ml_slave_frame(&m, 400, 2, KM_T_SLAVE_REPORT, p, 3);
    }
    /* keep the host alive, then let SLAVE2 time out (last report at 10) */
    ml_host_frame(&m, 505, KM_T_STATUS_POLL, 0, 0);
    g_nsent = 0;
    ml_tick(&m, 510);
    CHECK(m.slave[1].heard == 0 && g_gate[2] == 0);
    CHECK(m.target == 0);
    CHECK(m.slave[1].leds == 0x02 && m.slave[1].version == SPEC_VERSION);
    CHECK(count_sent(2, KM_T_ALL_UP) == 1);

    /* LINK_BEAT every 100 ms to all three, payload = is target */
    ml_init(&m);
    slave_report(&m, 0, 1, 0x01, 0);
    ml_button(&m, 1, 1);
    g_nsent = 0;
    for (now = 2; now <= 100; now++)
        ml_tick(&m, now);
    CHECK(count_sent(1, KM_T_LINK_BEAT) == 1 && count_sent(2, KM_T_LINK_BEAT) == 1 &&
          count_sent(3, KM_T_LINK_BEAT) == 1);
    CHECK(g_sent[0].type == KM_T_LINK_BEAT && g_sent[0].p[0] == 1);

    /* host watchdog: alive flag drops 500 ms after the last host frame,
     * ALL_UP to all, target back to PC A */
    ml_init(&m);
    slave_report(&m, 0, 1, 0x01, 0);
    ml_host_frame(&m, 0, KM_T_STATUS_POLL, 0, 0);
    t = 1;
    ml_host_frame(&m, 100, KM_T_TARGET_SET, &t, 1);
    slave_report(&m, 400, 1, 0x01, 0);
    g_nsent = 0;
    ml_tick(&m, 599);
    CHECK(m.flags & KM_MF_HOST_ALIVE);
    ml_tick(&m, 600);
    CHECK(!(m.flags & KM_MF_HOST_ALIVE) && m.target == 0);
    CHECK(count_sent(1, KM_T_ALL_UP) >= 1 && count_sent(3, KM_T_ALL_UP) == 1);

    /* SLAVE_TO_BOOT_FWD: empty payload = SLAVE1, current target dropped */
    ml_init(&m);
    slave_report(&m, 0, 1, 0x01, 0);
    ml_button(&m, 1, 1);
    g_nsent = 0;
    ml_host_frame(&m, 2, KM_T_SLAVE_TO_BOOT_FWD, 0, 0);
    CHECK(m.target == 0 && count_sent(1, KM_T_SLAVE_TO_BOOT) == 1);
    t = 3;   /* queued even though SLAVE3 is not heard */
    ml_host_frame(&m, 3, KM_T_SLAVE_TO_BOOT_FWD, &t, 1);
    CHECK(count_sent(3, KM_T_SLAVE_TO_BOOT) == 1);

    /* MASTER_TO_BOOT: due 20 ms later, also across counter wrap */
    ml_init(&m);
    ml_host_frame(&m, 0xFFFFFFF0u, KM_T_MASTER_TO_BOOT, 0, 0);
    CHECK(!ml_boot_due(&m, 0xFFFFFFF0u + 19u));
    CHECK(ml_boot_due(&m, 0xFFFFFFF0u + 20u));

    /* TC to the same target is a successful change and rewrites origin */
    ml_init(&m);
    CHECK(ml_target_change(&m, 1, 0, ML_ORIGIN_PANEL) == 1);
    CHECK(m.flags & KM_MF_BY_BUTTON);
    CHECK(ml_target_change(&m, 2, 0, ML_ORIGIN_REMOTE_PC) == 1);
    CHECK(!(m.flags & KM_MF_BY_BUTTON) && (m.flags & KM_MF_BY_SLAVE_PC));
    CHECK(ml_target_change(&m, 3, 4, ML_ORIGIN_HOST) == 0);
}

/* ------------------------------------------------------------------ */
/* hid_queue                                                           */
/* ------------------------------------------------------------------ */
static int drain_boot(struct hidq *q, int out[][2], int max)
{
    uint8_t r[7];
    int k = 0;
    while (k < max && hidq_mouse_build(q, 1, r) == 3u) {
        out[k][0] = (int8_t)r[1];
        out[k][1] = (int8_t)r[2];
        k++;
        hidq_mouse_sent(q, 1);
    }
    return k;
}

static void test_hid_queue(void)
{
    struct hidq q;
    int got[8][2];
    int k;
    uint8_t r[7];
    uint8_t kb_reports[8] = { 2, 0, 4, 0, 0, 0, 0, 0 };
    unsigned i;
    uint16_t u;

    /* 11 section 7: boot protocol carries the remainder */
    hidq_init(&q);
    hidq_push_mouse(&q, 0, 300, 0, 0, 0);
    k = drain_boot(&q, got, 8);
    CHECK(k == 3 && got[0][0] == 127 && got[1][0] == 127 && got[2][0] == 46 &&
          got[0][1] == 0 && got[2][1] == 0);

    hidq_init(&q);
    hidq_push_mouse(&q, 0, -200, 50, 0, 0);
    k = drain_boot(&q, got, 8);
    CHECK(k == 2 && got[0][0] == -127 && got[0][1] == 50 &&
          got[1][0] == -73 && got[1][1] == 0);

    hidq_init(&q);
    hidq_push_mouse(&q, 0, 127, -128, 0, 0);
    k = drain_boot(&q, got, 8);
    CHECK(k == 2 && got[0][0] == 127 && got[0][1] == -127 &&
          got[1][0] == 0 && got[1][1] == -1);

    /* boot: wheel/pan dropped, buttons masked to 3 bits */
    hidq_init(&q);
    hidq_push_mouse(&q, 0x1F, 0, 0, 5, -3);
    CHECK(hidq_mouse_build(&q, 1, r) == 3u && r[0] == 0x07 && r[1] == 0 && r[2] == 0);
    hidq_mouse_sent(&q, 1);
    CHECK(hidq_mouse_build(&q, 1, r) == 0u);

    /* report protocol: 16-bit clamp, wheel clamp, remainder carried */
    hidq_init(&q);
    hidq_push_mouse(&q, 0x21, 40000, -5, 200, -1);
    CHECK(hidq_mouse_build(&q, 0, r) == 7u);
    CHECK(hex_eq(r, 7, "01 FF 7F FB FF 7F FF"));
    hidq_mouse_sent(&q, 0);
    CHECK(hidq_mouse_build(&q, 0, r) == 7u && hex_eq(r, 7, "01 41 1C 00 00 49 00"));
    hidq_mouse_sent(&q, 0);
    CHECK(hidq_mouse_build(&q, 0, r) == 0u);

    /* merge with same buttons, new entry on change, button-only sent once */
    hidq_init(&q);
    hidq_push_mouse(&q, 0, 10, 0, 0, 0);
    hidq_push_mouse(&q, 0, 5, 1, 0, 0);
    hidq_push_mouse(&q, 1, 0, 0, 0, 0);
    hidq_push_mouse(&q, 0, 0, 0, 0, 0);
    CHECK(q.mouse_count == 3);
    CHECK(hidq_mouse_build(&q, 0, r) == 7u && hex_eq(r, 7, "00 0F 00 01 00 00 00"));
    hidq_mouse_sent(&q, 0);
    CHECK(hidq_mouse_build(&q, 0, r) == 7u && r[0] == 1);
    hidq_mouse_sent(&q, 0);
    CHECK(hidq_mouse_build(&q, 0, r) == 7u && r[0] == 0);
    hidq_mouse_sent(&q, 0);
    CHECK(q.mouse_count == 0);

    /* full mouse queue: a different button state merges into the newest */
    hidq_init(&q);
    for (i = 0; i < 16u; i++)
        hidq_push_mouse(&q, (uint8_t)(i & 1u), 1, 0, 0, 0);
    hidq_push_mouse(&q, 4, 1, 0, 0, 0);
    CHECK(q.mouse_count == 16 && q.mouse[(q.mouse_first + 15u) % 16u].buttons == 4 &&
          q.mouse[(q.mouse_first + 15u) % 16u].dx == 2);

    /* keyboard: full queue overwrites the newest entry */
    hidq_init(&q);
    for (i = 0; i < 17u; i++) {
        kb_reports[2] = (uint8_t)(4 + i);
        hidq_push_kbd(&q, kb_reports);
    }
    CHECK(q.kbd_count == 16);
    CHECK(hidq_kbd_peek(&q)[2] == 4);
    for (i = 0; i < 15u; i++)
        hidq_kbd_pop(&q);
    CHECK(hidq_kbd_peek(&q)[2] == 4 + 16);

    /* ALL_UP: releases only what was last queued as pressed */
    hidq_init(&q);
    hidq_all_up(&q);
    CHECK(q.kbd_count == 0 && q.mouse_count == 0 && q.consumer_count == 0);
    kb_reports[2] = 4;
    hidq_push_kbd(&q, kb_reports);
    hidq_push_mouse(&q, 1, 0, 0, 0, 0);
    hidq_push_consumer(&q, 0x00E9);
    hidq_all_up(&q);
    CHECK(q.kbd_count == 2 && q.mouse_count == 2 && q.consumer_count == 2);
    hidq_kbd_pop(&q);
    CHECK(hex_eq(hidq_kbd_peek(&q), 8, "00 00 00 00 00 00 00 00"));
    hidq_consumer_pop(&q);
    CHECK(hidq_consumer_peek(&q, &u) && u == 0);
    hidq_all_up(&q);   /* nothing pressed any more */
    CHECK(q.kbd_count == 1 && q.mouse_count == 2 && q.consumer_count == 1);

    /* consumer queue depth 8, overwrite newest */
    hidq_init(&q);
    for (i = 0; i < 9u; i++)
        hidq_push_consumer(&q, (uint16_t)(0x100 + i));
    CHECK(q.consumer_count == 8);
    for (i = 0; i < 7u; i++)
        hidq_consumer_pop(&q);
    CHECK(hidq_consumer_peek(&q, &u) && u == 0x108);
}

/* ------------------------------------------------------------------ */
/* serial number                                                       */
/* ------------------------------------------------------------------ */
static void test_serial(void)
{
    uint32_t hw_uid[3], rec[5], w[3];
    uint8_t d[SERIAL_DESC_LEN];

    /* 07 section 7 example serial descriptor */
    w[0] = 0x01234567u; w[1] = 0x89ABCDEFu; w[2] = 0x01234567u;
    serial_make_desc(d, w);
    CHECK(hex_eq(d, sizeof d,
        "32 03 30 00 31 00 32 00 33 00 34 00 35 00 36 00 37 00 38 00 39 00 41 00 "
        "42 00 43 00 44 00 45 00 46 00 30 00 31 00 32 00 33 00 34 00 35 00 36 00 37 00"));

    /* clone part (UID zero) + valid page from 11 section 6 */
    hw_uid[0] = hw_uid[1] = hw_uid[2] = 0;
    rec[0] = 0x4E53314Bu; rec[1] = 0x01234567u; rec[2] = 0x89ABCDEFu;
    rec[3] = 0x01234567u; rec[4] = 0x3807035Bu;
    serial_select(w, hw_uid, rec);
    CHECK(w[0] == 0x01234567u && w[1] == 0x89ABCDEFu && w[2] == 0x01234567u);

    /* valid UID wins */
    hw_uid[0] = 1; hw_uid[1] = 0; hw_uid[2] = 0;
    serial_select(w, hw_uid, rec);
    CHECK(w[0] == 1 && w[1] == 0 && w[2] == 0);

    /* all-ones UID and a broken page give zeros */
    hw_uid[0] = hw_uid[1] = hw_uid[2] = 0xFFFFFFFFu;
    rec[4] ^= 1u;
    serial_select(w, hw_uid, rec);
    CHECK(w[0] == 0 && w[1] == 0 && w[2] == 0);
    serial_make_desc(d, w);
    CHECK(d[0] == 50 && d[1] == 3 && d[2] == '0' && d[48] == '0' && d[49] == 0);
}

int main(void)
{
    test_status_samples();
    test_master_rules();
    test_hid_queue();
    test_serial();
    printf("%u checks, %u failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
