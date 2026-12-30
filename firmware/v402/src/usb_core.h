/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * usb_core.h - polled full-speed device engine for the STM32F103 USB
 * peripheral (docs/spec/03 section 2, 05 section 3). No interrupts are used;
 * the role main loop calls usb_poll().
 *
 * The engine owns EP0 and the standard requests. Everything role specific
 * (descriptors, class/vendor requests, data endpoints, extra buffer-table
 * entries) is reached through struct usb_role.
 */
#ifndef APP_USB_CORE_H
#define APP_USB_CORE_H

#include <stdint.h>

#include "mcu_regs.h"

struct usb_setup {
    uint8_t  bmRequestType;
    uint8_t  bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
};

/* Request handlers return 1 when they started a reply (usb_ctl_reply,
 * usb_ctl_ack or usb_ctl_receive), 0 to make the engine STALL EP0. */
struct usb_role {
    /* Bus reset: fill the buffer-table entries of endpoints >= 1 and reset
     * role state. EP0 and the other entries are set by the engine. */
    void (*reset_hook)(void);
    /* SET_CONFIGURATION, after the value was stored. */
    void (*set_configuration)(uint8_t value);
    /* CLEAR_FEATURE(ENDPOINT_HALT) for endpoint number ep (1..15), only
     * called while configured. */
    void (*clear_halt)(unsigned ep);
    /* GET_DESCRIPTOR. Return 1 and set *data and *len, or 0 to stall. */
    int (*descriptor_req)(const struct usb_setup *s, const uint8_t **data,
                          uint16_t *len);
    int (*class_req)(const struct usb_setup *s);
    int (*vendor_req)(const struct usb_setup *s);
    /* CTR on endpoint ep >= 1; the role must clear the CTR bits. */
    void (*endpoint_event)(unsigned ep, uint32_t ep_reg);
    /* Called once per poll with the ISTR snapshot (before the flags are
     * acknowledged), for suspend tracking. May be 0. */
    void (*bus_events)(uint32_t isr_snap);
};

/* Enable the USB clock and bring the macro out of reset (polled). */
void usb_init(const struct usb_role *role);
void usb_poll(void);

/* Current configuration value (0 = not configured). */
uint8_t usb_configuration(void);

/* ---- control transfer replies (use inside request handlers) ---------- */
/* IN data stage of min(len, wLength) bytes. data must stay valid until the
 * transfer ends (use const tables or static buffers). */
void usb_ctl_reply(const uint8_t *data, uint16_t len);
/* Zero-length status stage for a request without data. */
void usb_ctl_ack(void);
/* Receive an OUT data stage of wLength bytes (<= 64) into buf; done() is
 * called when wLength bytes or a short packet arrived. done() returns 1 to
 * acknowledge with a zero-length status, 0 to stall. */
typedef int (*usb_out_done_fn)(const uint8_t *data, uint16_t len);
void usb_ctl_receive(uint8_t *buf, uint16_t len, usb_out_done_fn done);

/* ---- endpoint and packet-memory helpers ------------------------------ */
void usb_bt_set(unsigned ep, uint16_t addr_tx, uint16_t addr_rx,
                uint16_t count_rx);
/* (Re)initialise an endpoint in one register write: type, address,
 * DTOG_RX = DTOG_TX = 0, the given STAT values, CTR bits cleared. */
void usb_ep_init(unsigned ep, uint32_t type, unsigned stat_rx, unsigned stat_tx);
void usb_ep_set_stat_tx(unsigned ep, unsigned stat);
void usb_ep_set_stat_rx(unsigned ep, unsigned stat);
void usb_ep_clear_ctr_tx(unsigned ep);
void usb_ep_clear_ctr_rx(unsigned ep);
/* Copy n bytes to PMA at the endpoint's TX buffer, set COUNT_TX and make
 * the endpoint VALID for transmission. */
void usb_ep_transmit(unsigned ep, uint16_t pma_addr, const uint8_t *data,
                     unsigned n);
/* Received byte count of the endpoint (COUNT_RX, 10 bits). */
unsigned usb_ep_rx_count(unsigned ep);
void usb_pma_load(uint16_t pma_addr, uint8_t *dst, unsigned n);

/* Standard request codes */
#define USB_REQ_GET_STATUS        0x00u
#define USB_REQ_CLEAR_FEATURE     0x01u
#define USB_REQ_SET_FEATURE       0x03u
#define USB_REQ_SET_ADDRESS       0x05u
#define USB_REQ_GET_DESCRIPTOR    0x06u
#define USB_REQ_GET_CONFIGURATION 0x08u
#define USB_REQ_SET_CONFIGURATION 0x09u
#define USB_REQ_GET_INTERFACE     0x0Au
#define USB_REQ_SET_INTERFACE     0x0Bu

#define USB_RT_TYPE_MASK          0x60u
#define USB_RT_TYPE_STANDARD      0x00u
#define USB_RT_TYPE_CLASS         0x20u
#define USB_RT_TYPE_VENDOR        0x40u
#define USB_RT_RECIP_MASK         0x1Fu
#define USB_RT_RECIP_DEVICE       0x00u
#define USB_RT_RECIP_INTERFACE    0x01u
#define USB_RT_RECIP_ENDPOINT     0x02u

#define USB_FEATURE_ENDPOINT_HALT 0x00u

/* EP0 packet memory (both roles) */
#define USB_PMA_EP0_TX            0x40u
#define USB_PMA_EP0_RX            0x80u

#endif /* APP_USB_CORE_H */
