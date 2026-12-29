/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * dfu.h - DFU 1.1 class (DFU mode only, one alternate setting) for the
 * application area (spec 03 sections 4 and 5).
 */
#ifndef BL_DFU_H
#define BL_DFU_H

#include <stdint.h>

/* DFU 1.1 bState values */
#define DFU_STATE_IDLE            2u
#define DFU_STATE_DNLOAD_SYNC     3u
#define DFU_STATE_DNBUSY          4u   /* never reported */
#define DFU_STATE_DNLOAD_IDLE     5u
#define DFU_STATE_MANIFEST_SYNC   6u
#define DFU_STATE_MANIFEST        7u   /* never reported */
#define DFU_STATE_MANIFEST_WAIT   8u   /* never reported */
#define DFU_STATE_UPLOAD_IDLE     9u
#define DFU_STATE_ERROR           10u

/* DFU 1.1 bStatus values */
#define DFU_STATUS_OK             0x00u
#define DFU_STATUS_ERR_WRITE      0x03u   /* defined, never produced */
#define DFU_STATUS_ERR_ERASE      0x04u
#define DFU_STATUS_ERR_PROG       0x06u
#define DFU_STATUS_ERR_VERIFY     0x07u
#define DFU_STATUS_ERR_ADDRESS    0x08u
#define DFU_STATUS_ERR_NOTDONE    0x09u
#define DFU_STATUS_ERR_STALLEDPKT 0x0Fu

void    dfu_init(void);
uint8_t dfu_current_state(void);

/* Returns 1 once after DETACH or a finished manifestation asked for a reset. */
int dfu_take_reset_request(void);

#endif /* BL_DFU_H */
