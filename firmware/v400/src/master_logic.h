/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * master_logic.h - MASTER role state machine without hardware access
 * (docs/spec/05 sections 4-9, 11). master.c supplies the I/O hooks below
 * and drives it; the host unit test supplies stubs.
 */
#ifndef APP_MASTER_LOGIC_H
#define APP_MASTER_LOGIC_H

#include <stdint.h>

#include "wire_protocol.h"

/* Origin of a target change request. */
enum ml_origin {
    ML_ORIGIN_HOST = 0,      /* host command or internal fallback */
    ML_ORIGIN_PANEL,         /* MASTER button */
    ML_ORIGIN_REMOTE_PC      /* SLAVE PC asked (BACK_TO_PC_A) */
};

struct ml_slave {
    uint8_t heard;
    uint8_t flags;           /* last slave flags */
    uint8_t leds;            /* last PC LED byte (kept while down) */
    uint16_t version;        /* last version word (kept while down) */
    uint32_t last_report;    /* time of the last SLAVE_REPORT */
};

struct master_state {
    uint8_t target;          /* 0 = PC A, 1..3 */
    uint8_t flags;           /* KM_MF_* */
    uint32_t reject_time;
    uint32_t last_host;      /* time of the last valid host frame */
    struct ml_slave slave[KM_SLAVE_COUNT];   /* index n-1 */

    uint8_t status_request;
    uint8_t seen_flags;      /* values at the last status check */
    uint8_t seen_target;
    uint32_t last_status_period;
    uint32_t last_beat;

    uint8_t boot_pending;    /* MASTER_TO_BOOT received */
    uint32_t boot_time;

    uint8_t traffic_seen;    /* a report was forwarded at least once */
    uint32_t traffic_time;
};

/* ---- hooks implemented by the platform (master.c / test stubs) ------- */
/* Queue one frame on the UART of SLAVE n (1..3). Return 1 if queued. */
int ml_io_uart_frame(unsigned n, uint8_t type, const uint8_t *payload,
                     unsigned len);
/* Gate the TX pin of SLAVE n on (1) or off (0). */
void ml_io_tx_gate(unsigned n, int on);

/* ---- logic ----------------------------------------------------------- */
void ml_init(struct master_state *m);

/* Target change TC(t, origin). Returns 1 if accepted. */
int ml_target_change(struct master_state *m, uint32_t now, unsigned t,
                     enum ml_origin origin);

/* SLAVE n (1..3) is ready: heard and its S_ENUMERATED flag set. */
int ml_slave_ready(const struct master_state *m, unsigned n);

/* Valid frame from the host (USB EP 0x01). */
void ml_host_frame(struct master_state *m, uint32_t now, uint8_t type,
                   const uint8_t *payload, uint8_t len);

/* Valid frame from SLAVE n (1..3). */
void ml_slave_frame(struct master_state *m, uint32_t now, unsigned n,
                    uint8_t type, const uint8_t *payload, uint8_t len);

/* A debounced button press: 0 = PC A button, 1..3 = SLAVE n button. */
void ml_button(struct master_state *m, uint32_t now, unsigned which);

/* 1 ms tasks 3..5 and the status-request part of 6: host watchdog,
 * SLAVE watchdogs, LINK_BEAT, change/periodic status requests. */
void ml_tick(struct master_state *m, uint32_t now);

/* Build the 16-byte status record. */
void ml_build_status(const struct master_state *m, uint8_t rec[KM_STATUS_SIZE],
                     uint16_t version);

/* LED rule of 05 section 9 item 8: 1 = lit. */
int ml_led_lit(const struct master_state *m, uint32_t now);

/* Bootloader entry is due (pending and 20 ms elapsed). */
int ml_boot_due(const struct master_state *m, uint32_t now);

/* Queue ALL_UP to all three UARTs. */
void ml_all_up_everywhere(void);

#endif /* APP_MASTER_LOGIC_H */
