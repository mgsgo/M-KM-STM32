/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * serial_no.h - USB serial number (string index 3), application variant of
 * the selection rule in docs/spec/01 section 3 / 02 section 2.1:
 *   valid hardware UID -> UID words
 *   else valid device-ID page -> its three ID words
 *   else zeros.
 */
#ifndef APP_SERIAL_NO_H
#define APP_SERIAL_NO_H

#include <stdint.h>

#include "usb_ids.h"

/* 2-byte header + 24 UTF-16LE characters = 50 bytes. */
#define SERIAL_DESC_LEN (2u + 2u * KM_USB_SERIAL_CHARS)

/* Pure: pick the three ID words from a UID and a device-ID record. */
void serial_select(uint32_t out[3], const uint32_t hw_uid[3],
                   const uint32_t idrec[5]);

/* Pure: "%08X%08X%08X" as a USB string descriptor (no terminator). */
void serial_make_desc(uint8_t desc[SERIAL_DESC_LEN], const uint32_t w[3]);

/* Read the hardware and fill g_serial_desc. */
void sn_load(void);

extern uint8_t g_serial_desc[SERIAL_DESC_LEN];

#endif /* APP_SERIAL_NO_H */
