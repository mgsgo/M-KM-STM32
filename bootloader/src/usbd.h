/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * usbd.h - polled USB full-speed device core with a single control endpoint
 * (spec 03 section 2).
 *
 * A request handler finishes every SETUP with exactly one of:
 *   ctl_send()     IN data stage (truncated to wLength by the core)
 *   ctl_ack()      no data stage, zero-length status IN
 *   ctl_receive()  OUT data stage into a caller buffer
 *   ctl_stall()    STALL both directions of EP0
 */
#ifndef BL_USBD_H
#define BL_USBD_H

#include <stdint.h>

typedef struct {
    uint8_t  bmRequestType;
    uint8_t  bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} usb_setup_t;

void ctl_engine_start(void);
void ctl_engine_service(void);

void ctl_send(const void *data, uint16_t len);
void ctl_ack(void);
void ctl_receive(uint8_t *buf, uint16_t len);
void ctl_stall(void);

/* Hooks implemented by the class (dfu.c). */
void dfu_on_bus_reset(void);
void dfu_on_class_request(const usb_setup_t *req);
void dfu_on_data_out(const uint8_t *data, uint16_t len);

#endif /* BL_USBD_H */
