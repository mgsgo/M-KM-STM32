/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* XVC (JTAG) function. Origin: written for this project and its companion
 * STM32F103 JTAG adapter project; no third-party code. See THIRD_PARTY.md. */
/* Internal interface between xvc.c (protocol + shift engine) and xvc_usb.c. */
#ifndef XVC_CORE_H
#define XVC_CORE_H

#include <stdint.h>

void     xvc_core_reset(void);                      /* drop frame and reply, keep clock/enable */
int      xvc_core_can_rx(void);                     /* 0 while a complete request is being answered */
void     xvc_core_rx(const uint8_t *b, uint32_t n); /* one OUT packet */
void     xvc_core_step(void);                       /* one unit of work */
uint32_t xvc_core_tx(uint8_t *pkt);                 /* next IN packet (<= 64), 0 = nothing yet */

#endif
