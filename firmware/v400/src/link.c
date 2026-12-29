/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * link.c - frame link layer (docs/spec/04).
 */
#include <stdint.h>

#include "wire_protocol.h"
#include "uart.h"
#include "link.h"

int link_send(unsigned ch, uint8_t type, const uint8_t *payload, unsigned len)
{
    uint8_t frame[KM_FRAME_MAX_SIZE];
    size_t n = km_frame_encode(frame, type, payload, len);
    return serport_put(ch, frame, (unsigned)n);
}

void link_drain(unsigned ch, struct km_parser *p, link_frame_fn handler)
{
    uint8_t b;
    while (serport_get(ch, &b)) {
        if (km_parser_feed(p, b))
            handler(ch, p);
    }
}
