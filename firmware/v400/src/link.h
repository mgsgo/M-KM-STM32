/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * link.h - frame link layer on top of the UART driver and the shared
 * framing code in include/wire_protocol.h.
 */
#ifndef APP_LINK_H
#define APP_LINK_H

#include <stdint.h>

#include "wire_protocol.h"

/* Encode one frame (payload truncated to 16 bytes) and queue it on UART
 * channel ch (0-based). All or nothing. Returns 1 if queued. */
int link_send(unsigned port, uint8_t msg_type, const uint8_t *body, unsigned body_len);

/* Drain UART channel ch through parser p. Calls handler(ch, parser) once per
 * complete frame with a correct CRC. */
typedef void (*link_frame_fn)(unsigned ch, const struct km_parser *frame);
void link_drain(unsigned ch, struct km_parser *p, link_frame_fn handler);

#endif /* APP_LINK_H */
