/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * flash.h - on-chip flash erase/program with read-back (spec 03 section 4.4).
 */
#ifndef BL_FLASH_H
#define BL_FLASH_H

#include <stdint.h>

typedef enum {
    FL_OK = 0,
    FL_ERR_PROG,     /* PGERR or WRPRTERR after a write or erase */
    FL_ERR_VERIFY    /* read-back differs from the written halfword */
} fl_result_t;

/* End (exclusive) of the area the bootloader may program and read. */
uint32_t fl_app_end(void);

void fl_unlock(void);
void fl_lock(void);

/* Erase the 1 KB page that starts at `page_addr`. */
fl_result_t fl_erase_page(uint32_t page_addr);

/* Program `len` bytes at the halfword-aligned address `addr`, halfword by
 * halfword. 0xFFFF halfwords are skipped; an odd last byte is padded with
 * 0xFF. Flash must be unlocked. */
fl_result_t fl_program(uint32_t addr, const uint8_t *src, uint32_t len);

#endif /* BL_FLASH_H */
