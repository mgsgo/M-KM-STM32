/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * version.h - firmware version word shared by the bootloader and the
 * application (both roles).
 *
 * Encoding (spec 04 section 5): 16-bit word, high byte = major, low byte =
 * minor. Displayed as "major.minor" with the minor printed as two decimal
 * digits of the low byte, e.g. 0x0400 -> "4.00".
 *
 * Host programs require at least 0x0101 on a SLAVE for "back to PC A"
 * (spec 00 section 6), so any value >= 0x0101 is compatible.
 *
 * Note: the golden vectors in docs/spec/11-test-vectors.md use 0x0301. Those
 * vectors are reproduced with that literal value in the tests; frames from
 * this firmware carry KM_FW_VERSION instead.
 */
#ifndef KM_VERSION_H
#define KM_VERSION_H

#define KM_FW_VERSION_MAJOR 4u
#define KM_FW_VERSION_MINOR 2u

/* 0x0402 = "4.02" */
#define KM_FW_VERSION ((KM_FW_VERSION_MAJOR << 8) | KM_FW_VERSION_MINOR)

/* Same value as a string, for logs and documentation. */
#define KM_FW_VERSION_TEXT "4.02"

#endif /* KM_VERSION_H */
