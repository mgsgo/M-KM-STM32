/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * freestanding_check.c - compile-only check that the shared headers build
 * with -ffreestanding (no hosted C library headers), as on the MCU.
 */
#include "version.h"
#include "usb_ids.h"
#include "flash_layout.h"
#include "wire_protocol.h"
#include "board_pins.h"
#include "mcu_regs.h"

size_t km_freestanding_probe(uint8_t *out, const uint8_t *in, size_t n);

size_t km_freestanding_probe(uint8_t *out, const uint8_t *in, size_t n)
{
    struct km_parser p;
    size_t i, frames = 0;
    km_parser_init(&p);
    for (i = 0; i < n; i++)
        if (km_parser_feed(&p, in[i]))
            frames += km_frame_encode(out, p.type, p.payload, p.len);
    return frames + (size_t)km_uid_is_valid(UID_W0, UID_W1, UID_W2);
}
