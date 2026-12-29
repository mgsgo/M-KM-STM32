/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * desc.h - USB descriptors of the bootloader personality (spec 01, 03, 07).
 *
 * All descriptors except the serial-number string are constant tables in
 * flash. The symbol names are stable: scripts/check_descriptors.py finds
 * them in the ELF and compares their bytes with the golden tables in
 * docs/spec/07-hid-and-descriptors.md.
 */
#ifndef BL_DESC_H
#define BL_DESC_H

#include <stdint.h>

typedef struct {
    const void *data;
    uint16_t    len;
} desc_ref_t;

/* Looks up GET_DESCRIPTOR(type, index). Returns 0 if the descriptor does not
 * exist (the request is then stalled). */
int desc_lookup(uint8_t type, uint8_t index, desc_ref_t *out);

/* The MS OS 2.0 descriptor set (answer to the vendor request). */
desc_ref_t desc_msos20_set(void);

/* Builds string descriptor 3 from the three serial words (%08X%08X%08X). */
void desc_set_serial(const uint32_t words[3]);

#endif /* BL_DESC_H */
