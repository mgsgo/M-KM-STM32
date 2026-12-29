/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * hid_queue.h - SLAVE report queues (docs/spec/06 section 2).
 *
 * Hardware independent; also built by the host unit test.
 */
#ifndef APP_HID_QUEUE_H
#define APP_HID_QUEUE_H

#include <stdint.h>

#include "board_pins.h"

#define HIDQ_KBD_LEN          8u
#define HIDQ_MOUSE_REPORT_LEN 7u   /* report protocol */
#define HIDQ_MOUSE_BOOT_LEN   3u   /* boot protocol */

struct hidq_mouse {
    uint8_t buttons;
    int32_t dx, dy, wheel, pan;    /* accumulators */
};

struct hidq {
    uint8_t kb_reports[KM_SLAVE_KBD_QUEUE_DEPTH][HIDQ_KBD_LEN];
    uint8_t kbd_first, kbd_count;

    struct hidq_mouse mouse[KM_SLAVE_MOUSE_QUEUE_DEPTH];
    uint8_t mouse_first, mouse_count;

    uint16_t consumer[KM_SLAVE_CONSUMER_QUEUE_DEPTH];
    uint8_t consumer_first, consumer_count;

    /* Last *queued* values, used by ALL_UP. */
    uint8_t last_kbd[HIDQ_KBD_LEN];
    uint8_t last_buttons;
    uint16_t last_consumer;
};

void hidq_init(struct hidq *q);

void hidq_push_kbd(struct hidq *q, const uint8_t report[HIDQ_KBD_LEN]);
void hidq_push_mouse(struct hidq *q, uint8_t buttons, int32_t dx, int32_t dy,
                     int32_t wheel, int32_t pan);
void hidq_push_consumer(struct hidq *q, uint16_t usage);

/* ALL_UP: queue releases for whatever was last queued as pressed. */
void hidq_all_up(struct hidq *q);

/* Keyboard / consumer: oldest entry (0 if empty) and pop. */
const uint8_t *hidq_kbd_peek(const struct hidq *q);
void hidq_kbd_pop(struct hidq *q);
int hidq_consumer_peek(const struct hidq *q, uint16_t *usage);
void hidq_consumer_pop(struct hidq *q);

/* Mouse: build the next input report from the oldest entry.
 * boot = 0: 7-byte report protocol report, boot = 1: 3-byte boot report.
 * Returns the report length, or 0 if the queue is empty. */
unsigned hidq_mouse_build(const struct hidq *q, int boot, uint8_t *out);
/* Call after the report built by hidq_mouse_build() was accepted by the
 * endpoint: subtracts what was sent (boot protocol: dx/dy only, wheel and
 * pan dropped) and pops the entry once nothing is left. */
void hidq_mouse_sent(struct hidq *q, int boot);

#endif /* APP_HID_QUEUE_H */
