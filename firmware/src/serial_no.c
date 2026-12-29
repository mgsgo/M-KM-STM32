/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * serial_no.c - USB serial number text from the hardware UID or the
 * bootloader's device-ID page (layout in include/flash_layout.h).
 */
#include <stdint.h>

#include "flash_layout.h"
#include "usb_ids.h"
#include "serial_no.h"

uint8_t g_serial_desc[SERIAL_DESC_LEN];

void serial_select(uint32_t out[3], const uint32_t hw_uid[3],
                   const uint32_t idrec[5])
{
    unsigned i;

    if (km_uid_is_valid(hw_uid[0], hw_uid[1], hw_uid[2])) {
        for (i = 0; i < 3u; i++)
            out[i] = hw_uid[i];
    } else if (km_idrec_is_valid(idrec)) {
        for (i = 0; i < 3u; i++)
            out[i] = idrec[1u + i];
    } else {
        for (i = 0; i < 3u; i++)
            out[i] = 0u;
    }
}

void serial_make_desc(uint8_t desc[SERIAL_DESC_LEN], const uint32_t w[3])
{
    static const char hex[16] = {
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
    };
    unsigned word, nib, pos = 2u;

    desc[0] = (uint8_t)SERIAL_DESC_LEN;
    desc[1] = 0x03u;                       /* STRING descriptor */
    for (word = 0; word < 3u; word++) {
        for (nib = 0; nib < 8u; nib++) {
            unsigned shift = 28u - 4u * nib; /* most significant nibble first */
            desc[pos++] = (uint8_t)hex[(w[word] >> shift) & 0xFu];
            desc[pos++] = 0u;
        }
    }
}

void sn_load(void)
{
    uint32_t hw_uid[3];
    uint32_t idrec[KM_IDREC_WORDS];
    uint32_t w[3];
    unsigned i;

    hw_uid[0] = *(volatile const uint32_t *)KM_UID_ADDR_W0;
    hw_uid[1] = *(volatile const uint32_t *)KM_UID_ADDR_W1;
    hw_uid[2] = *(volatile const uint32_t *)KM_UID_ADDR_W2;
    for (i = 0; i < KM_IDREC_WORDS; i++)
        idrec[i] = *(volatile const uint32_t *)(KM_IDPAGE_ADDR + 4u * i);

    serial_select(w, hw_uid, idrec);
    serial_make_desc(g_serial_desc, w);
}
