/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * hid_queue.c - SLAVE report queues.
 *
 * Keyboard and consumer: append; when full, overwrite the newest entry.
 * Mouse: merge into the newest entry when its buttons are unchanged (or the
 * queue is full), otherwise append, so the click order is kept.
 *
 * Boot-protocol mouse: dx/dy are clamped to +-127 per report and the
 * remainder stays in the entry for the following reports (intended
 * behaviour of docs/spec/06 section 2.5); wheel and pan are dropped.
 */
#include <stdint.h>

#include "wire_protocol.h"
#include "hid_queue.h"

#define KBD_DEPTH   KM_SLAVE_KBD_QUEUE_DEPTH
#define MOUSE_DEPTH KM_SLAVE_MOUSE_QUEUE_DEPTH
#define CONS_DEPTH  KM_SLAVE_CONSUMER_QUEUE_DEPTH

#define BOOT_XY_LIMIT 127

static void copy8(uint8_t *dst, const uint8_t *src)
{
    unsigned i;
    for (i = 0; i < HIDQ_KBD_LEN; i++)
        dst[i] = src[i];
}

static int32_t clamp32(int32_t v, int32_t limit)
{
    if (v > limit)
        return limit;
    if (v < -limit)
        return -limit;
    return v;
}

/* Saturating add, keeps the accumulators well defined under overload. */
static int32_t sat_add(int32_t a, int32_t b)
{
    if (b > 0 && a > INT32_MAX - b)
        return INT32_MAX;
    if (b < 0 && a < INT32_MIN - b)
        return INT32_MIN;
    return a + b;
}

void hidq_init(struct hidq *q)
{
    unsigned i;

    q->kbd_first = q->kbd_count = 0u;
    q->mouse_first = q->mouse_count = 0u;
    q->consumer_first = q->consumer_count = 0u;
    for (i = 0; i < HIDQ_KBD_LEN; i++)
        q->last_kbd[i] = 0u;
    q->last_buttons = 0u;
    q->last_consumer = 0u;
}

/* ---- keyboard --------------------------------------------------------- */
void hidq_push_kbd(struct hidq *q, const uint8_t report[HIDQ_KBD_LEN])
{
    unsigned slot;

    if (q->kbd_count < KBD_DEPTH) {
        slot = (q->kbd_first + q->kbd_count) % KBD_DEPTH;
        q->kbd_count++;
    } else {
        slot = (q->kbd_first + KBD_DEPTH - 1u) % KBD_DEPTH;  /* newest */
    }
    copy8(q->kb_reports[slot], report);
    copy8(q->last_kbd, report);
}

const uint8_t *hidq_kbd_peek(const struct hidq *q)
{
    return (q->kbd_count != 0u) ? q->kb_reports[q->kbd_first] : 0;
}

void hidq_kbd_pop(struct hidq *q)
{
    if (q->kbd_count == 0u)
        return;
    q->kbd_first = (uint8_t)((q->kbd_first + 1u) % KBD_DEPTH);
    q->kbd_count--;
}

/* ---- consumer ---------------------------------------------------------- */
void hidq_push_consumer(struct hidq *q, uint16_t usage)
{
    unsigned slot;

    if (q->consumer_count < CONS_DEPTH) {
        slot = (q->consumer_first + q->consumer_count) % CONS_DEPTH;
        q->consumer_count++;
    } else {
        slot = (q->consumer_first + CONS_DEPTH - 1u) % CONS_DEPTH;
    }
    q->consumer[slot] = usage;
    q->last_consumer = usage;
}

int hidq_consumer_peek(const struct hidq *q, uint16_t *usage)
{
    if (q->consumer_count == 0u)
        return 0;
    *usage = q->consumer[q->consumer_first];
    return 1;
}

void hidq_consumer_pop(struct hidq *q)
{
    if (q->consumer_count == 0u)
        return;
    q->consumer_first = (uint8_t)((q->consumer_first + 1u) % CONS_DEPTH);
    q->consumer_count--;
}

/* ---- mouse ------------------------------------------------------------- */
void hidq_push_mouse(struct hidq *q, uint8_t buttons, int32_t dx, int32_t dy,
                     int32_t wheel, int32_t pan)
{
    struct hidq_mouse *tail = 0;
    int merge = 0;

    q->last_buttons = buttons;
    if (q->mouse_count != 0u) {
        tail = &q->mouse[(q->mouse_first + q->mouse_count - 1u) % MOUSE_DEPTH];
        /* Same buttons, or no free slot: add the motion to the newest entry. */
        merge = (tail->buttons == buttons) || (q->mouse_count >= MOUSE_DEPTH);
    }
    if (merge && tail != 0) {
        tail->buttons = buttons;
        tail->dx = sat_add(tail->dx, dx);
        tail->dy = sat_add(tail->dy, dy);
        tail->wheel = sat_add(tail->wheel, wheel);
        tail->pan = sat_add(tail->pan, pan);
        return;
    }
    q->mouse[(q->mouse_first + q->mouse_count) % MOUSE_DEPTH] =
        (struct hidq_mouse){ .buttons = buttons, .dx = dx, .dy = dy,
                             .wheel = wheel, .pan = pan };
    q->mouse_count++;
}

unsigned hidq_mouse_build(const struct hidq *q, int boot, uint8_t *out)
{
    const struct hidq_mouse *e;

    if (q->mouse_count == 0u)
        return 0u;
    e = &q->mouse[q->mouse_first];

    if (boot) {
        out[0] = (uint8_t)(e->buttons & 0x07u);
        out[1] = (uint8_t)(int8_t)clamp32(e->dx, BOOT_XY_LIMIT);
        out[2] = (uint8_t)(int8_t)clamp32(e->dy, BOOT_XY_LIMIT);
        return HIDQ_MOUSE_BOOT_LEN;
    }

    out[0] = (uint8_t)(e->buttons & 0x1Fu);
    km_put_le16(&out[1], (uint16_t)(int16_t)clamp32(e->dx, KM_MOUSE_XY_LIMIT));
    km_put_le16(&out[3], (uint16_t)(int16_t)clamp32(e->dy, KM_MOUSE_XY_LIMIT));
    out[5] = (uint8_t)(int8_t)clamp32(e->wheel, KM_MOUSE_WHEEL_LIMIT);
    out[6] = (uint8_t)(int8_t)clamp32(e->pan, KM_MOUSE_WHEEL_LIMIT);
    return HIDQ_MOUSE_REPORT_LEN;
}

void hidq_mouse_sent(struct hidq *q, int boot)
{
    struct hidq_mouse *e;

    if (q->mouse_count == 0u)
        return;
    e = &q->mouse[q->mouse_first];

    if (boot) {
        e->dx -= clamp32(e->dx, BOOT_XY_LIMIT);
        e->dy -= clamp32(e->dy, BOOT_XY_LIMIT);
        e->wheel = 0;
        e->pan = 0;
    } else {
        e->dx -= clamp32(e->dx, KM_MOUSE_XY_LIMIT);
        e->dy -= clamp32(e->dy, KM_MOUSE_XY_LIMIT);
        e->wheel -= clamp32(e->wheel, KM_MOUSE_WHEEL_LIMIT);
        e->pan -= clamp32(e->pan, KM_MOUSE_WHEEL_LIMIT);
    }

    if (e->dx == 0 && e->dy == 0 && e->wheel == 0 && e->pan == 0) {
        q->mouse_first = (uint8_t)((q->mouse_first + 1u) % MOUSE_DEPTH);
        q->mouse_count--;
    }
}

/* ---- ALL_UP ------------------------------------------------------------ */
void hidq_all_up(struct hidq *q)
{
    static const uint8_t released[HIDQ_KBD_LEN] = { 0 };
    unsigned i;
    int any = 0;

    for (i = 0; i < HIDQ_KBD_LEN; i++)
        any |= (q->last_kbd[i] != 0u);
    if (any)
        hidq_push_kbd(q, released);
    if (q->last_buttons != 0u)
        hidq_push_mouse(q, 0u, 0, 0, 0, 0);
    if (q->last_consumer != 0u)
        hidq_push_consumer(q, 0u);
}
