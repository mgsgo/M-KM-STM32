/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* XVC (JTAG) function. Origin: written for this project and its companion
 * STM32F103 JTAG adapter project; no third-party code. See THIRD_PARTY.md. */
/*
 * xvc_usb.c - USB side of the XVC function: endpoints 3 (bulk OUT) and 4 (bulk
 * IN) on the usb_core.h engine. API: xvc.h.
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "usb_core.h"
#include "xvc.h"
#include "xvc_core.h"

_Static_assert(XVC_PMA_TX_OFF + XVC_EP_SIZE <= USB_PMA_SIZE, "packet memory");

static uint8_t s_configured, s_out_paused, s_in_busy;

static void arm_out(unsigned stat)
{
    usb_ep_init(XVC_EP_OUT, USB_EP_TYPE_BULK, stat, USB_EP_STAT_DISABLED);
}

static void arm_in(unsigned stat)
{
    usb_ep_init(XVC_EP_IN, USB_EP_TYPE_BULK, USB_EP_STAT_DISABLED, stat);
}

static void stop(void)
{
    s_out_paused = 0u;
    s_in_busy = 0u;
    xvc_enable(0);
    xvc_core_reset();
}

void xvc_usb_reset(void)
{
    usb_bt_set(XVC_EP_OUT, 0u, XVC_PMA_RX_OFF, USB_COUNT_RX_64B);
    usb_bt_set(XVC_EP_IN, XVC_PMA_TX_OFF, 0u, 0u);
    s_configured = 0u;
    stop();
}

void xvc_usb_configure(int configured)
{
    s_configured = (uint8_t)(configured != 0);
    stop();
    arm_out(configured ? USB_EP_STAT_VALID : USB_EP_STAT_DISABLED);
    arm_in(configured ? USB_EP_STAT_NAK : USB_EP_STAT_DISABLED);
}

int xvc_usb_clear_halt(unsigned ep)
{
    if (ep != XVC_EP_OUT && ep != XVC_EP_IN)
        return 0;
    if (!s_configured)
        return 1;
    xvc_core_reset();           /* the host uses this to resynchronise */
    if (ep == XVC_EP_IN) {
        arm_in(USB_EP_STAT_NAK);
        s_in_busy = 0u;
    } else {
        arm_out(USB_EP_STAT_VALID);
        s_out_paused = 0u;
    }
    return 1;
}

int xvc_usb_ep_event(unsigned ep, uint32_t ep_reg)
{
    if (ep == XVC_EP_OUT && (ep_reg & USB_EPR_CTR_RX) != 0u) {
        uint8_t buf[XVC_EP_SIZE];
        unsigned n = usb_ep_rx_count(XVC_EP_OUT);

        if (n > XVC_EP_SIZE)
            n = XVC_EP_SIZE;
        usb_pma_load(XVC_PMA_RX_OFF, buf, n);
        usb_ep_clear_ctr_rx(XVC_EP_OUT);
        xvc_core_rx(buf, n);
        if (xvc_core_can_rx())
            usb_ep_set_stat_rx(XVC_EP_OUT, USB_EP_STAT_VALID);
        else
            s_out_paused = 1u;  /* NAK until the reply is out */
        return 1;
    }
    if (ep == XVC_EP_IN && (ep_reg & USB_EPR_CTR_TX) != 0u) {
        usb_ep_clear_ctr_tx(XVC_EP_IN);
        s_in_busy = 0u;
        return 1;
    }
    return 0;
}

void xvc_poll(void)
{
    if (!s_configured)
        return;
    xvc_core_step();
    if (!s_in_busy) {
        uint8_t pkt[XVC_EP_SIZE];
        uint32_t n = xvc_core_tx(pkt);

        if (n != 0u) {
            s_in_busy = 1u;
            usb_ep_transmit(XVC_EP_IN, XVC_PMA_TX_OFF, pkt, n);
        }
    }
    if (s_out_paused && xvc_core_can_rx()) {
        s_out_paused = 0u;
        usb_ep_set_stat_rx(XVC_EP_OUT, USB_EP_STAT_VALID);
    }
}
