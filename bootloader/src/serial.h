/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * serial.h - choice of the 96-bit serial: hardware UID, else the device-ID
 * page, else a newly generated ID stored in that page (spec 01 section 3,
 * 02 section 2).
 */
#ifndef BL_SERIAL_H
#define BL_SERIAL_H

#include <stdint.h>

/* Fills words[0..2]. Must run with clocks and SysTick already set up (DFU
 * mode only). May erase/program the device-ID page once. */
void serial_select(uint32_t words[3]);

#endif /* BL_SERIAL_H */
