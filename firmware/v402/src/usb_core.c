/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * usb_core.c - polled USB device engine (EP0 control transfers, standard
 * requests, endpoint register and packet memory helpers).
 *
 * USB_EPnR rules (RM0008): CTR_RX/CTR_TX are cleared by writing 0 and kept
 * by writing 1; DTOG and STAT bits flip where a 1 is written; the address
 * field and the endpoint type and kind bits are plain read/write.
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "usb_ids.h"
#include "usb_core.h"

#define EPR(n) (USB->EPR[(n)])

#define BT_HWORD(off) USB_PMA_HWORD(off)

static const struct usb_role *s_role;
static uint8_t s_config;

/* EP0 control transfer state */
static struct {
    struct usb_setup setup;
    /* IN data stage */
    const uint8_t *in_ptr;
    uint16_t in_left;
    uint8_t in_active;
    uint8_t in_short;            /* reply shorter than wLength */
    uint8_t in_more;             /* another IN packet follows the loaded one */
    /* OUT data stage */
    uint8_t out_active;
    uint8_t *out_buf;
    uint16_t out_len;
    uint16_t out_got;
    usb_out_done_fn out_done;
    /* SET_ADDRESS is applied after its status stage */
    uint8_t addr_pending;
    uint8_t addr;
} s_ctl;

/* Small replies built by the engine. */
static uint8_t s_reply[2];

/* ------------------------------------------------------------------ */
/* Packet memory                                                       */
/* ------------------------------------------------------------------ */
static void usb_pma_store(uint16_t pma_addr, const uint8_t *src, unsigned n)
{
    volatile uint32_t *cell = (volatile uint32_t *)USB_PMA_ADDR(pma_addr);
    unsigned i;

    for (i = 0; i + 1u < n; i += 2u)
        *cell++ = (uint32_t)src[i] | ((uint32_t)src[i + 1u] << 8);
    if ((n & 1u) != 0u)
        *cell = src[n - 1u];
}

void usb_pma_load(uint16_t pma_addr, uint8_t *dst, unsigned n)
{
    volatile const uint32_t *cell = (volatile const uint32_t *)USB_PMA_ADDR(pma_addr);
    unsigned k;

    /* Byte k sits in the low (even k) or high (odd k) half of cell k/2. */
    for (k = 0; k < n; k++)
        dst[k] = (uint8_t)(cell[k >> 1] >> (8u * (k & 1u)));
}

void usb_bt_set(unsigned ep, uint16_t addr_tx, uint16_t addr_rx,
                uint16_t count_rx)
{
    BT_HWORD(USB_BT_ADDR_TX(ep)) = addr_tx;
    BT_HWORD(USB_BT_COUNT_TX(ep)) = 0u;
    BT_HWORD(USB_BT_ADDR_RX(ep)) = addr_rx;
    BT_HWORD(USB_BT_COUNT_RX(ep)) = count_rx;
}

unsigned usb_ep_rx_count(unsigned ep)
{
    return BT_HWORD(USB_BT_COUNT_RX(ep)) & USB_COUNT_RX_CNT_Msk;
}

/* ------------------------------------------------------------------ */
/* Endpoint registers                                                  */
/* ------------------------------------------------------------------ */
/* Change only the toggle-type bits in mask to the values in want. */
static void ep_set_toggles(unsigned ep, uint32_t mask, uint32_t want)
{
    uint32_t r = EPR(ep);
    EPR(ep) = (r & USB_EPR_RW_KEEP) | USB_EPR_CTR_RX | USB_EPR_CTR_TX |
              ((r ^ want) & mask);
}

void usb_ep_set_stat_tx(unsigned ep, unsigned stat)
{
    ep_set_toggles(ep, USB_EPR_STAT_TX_Msk, (uint32_t)stat << USB_EPR_STAT_TX_Pos);
}

void usb_ep_set_stat_rx(unsigned ep, unsigned stat)
{
    ep_set_toggles(ep, USB_EPR_STAT_RX_Msk, (uint32_t)stat << USB_EPR_STAT_RX_Pos);
}

static void ep_set_stat_both(unsigned ep, unsigned rx, unsigned tx)
{
    ep_set_toggles(ep, USB_EPR_STAT_RX_Msk | USB_EPR_STAT_TX_Msk,
                   ((uint32_t)rx << USB_EPR_STAT_RX_Pos) |
                   ((uint32_t)tx << USB_EPR_STAT_TX_Pos));
}

void usb_ep_clear_ctr_tx(unsigned ep)
{
    uint32_t r = EPR(ep);
    EPR(ep) = (r & USB_EPR_RW_KEEP) | USB_EPR_CTR_RX;
}

void usb_ep_clear_ctr_rx(unsigned ep)
{
    uint32_t r = EPR(ep);
    EPR(ep) = (r & USB_EPR_RW_KEEP) | USB_EPR_CTR_TX;
}

void usb_ep_init(unsigned ep, uint32_t type, unsigned stat_rx, unsigned stat_tx)
{
    uint32_t r = EPR(ep);
    uint32_t want = ((uint32_t)stat_rx << USB_EPR_STAT_RX_Pos) |
                    ((uint32_t)stat_tx << USB_EPR_STAT_TX_Pos);  /* DTOGs = 0 */
    EPR(ep) = type | ((uint32_t)ep & USB_EPR_EA_Msk) |
              ((r ^ want) & USB_EPR_TOGGLE_ALL);
}

void usb_ep_transmit(unsigned ep, uint16_t pma_addr, const uint8_t *data,
                     unsigned n)
{
    usb_pma_store(pma_addr, data, n);
    BT_HWORD(USB_BT_COUNT_TX(ep)) = n;
    usb_ep_set_stat_tx(ep, USB_EP_STAT_VALID);
}

/* ------------------------------------------------------------------ */
/* Control transfers                                                   */
/* ------------------------------------------------------------------ */
static void ctl_halt(void)
{
    ep_set_stat_both(0u, USB_EP_STAT_STALL, USB_EP_STAT_STALL);
}

/* Load the next IN packet. Whether another one has to follow is decided
 * per packet: more data, or a full-size packet that ends a reply shorter
 * than wLength (the host then needs a zero-length packet to see the end). */
static void ctl_next_in(void)
{
    uint16_t n = (s_ctl.in_left < KM_USB_EP0_SIZE) ? s_ctl.in_left
                                                    : (uint16_t)KM_USB_EP0_SIZE;

    usb_ep_transmit(0u, USB_PMA_EP0_TX, s_ctl.in_ptr, n);
    s_ctl.in_ptr += n;
    s_ctl.in_left = (uint16_t)(s_ctl.in_left - n);
    s_ctl.in_more = (s_ctl.in_left != 0u ||
                     (s_ctl.in_short && n == KM_USB_EP0_SIZE)) ? 1u : 0u;
}

void usb_ctl_reply(const uint8_t *data, uint16_t len)
{
    uint16_t asked = s_ctl.setup.wLength;

    s_ctl.in_ptr = data;
    s_ctl.in_left = (len < asked) ? len : asked;
    s_ctl.in_short = (s_ctl.in_left < asked) ? 1u : 0u;
    s_ctl.in_active = 1u;
    ctl_next_in();
}

void usb_ctl_ack(void)
{
    BT_HWORD(USB_BT_COUNT_TX(0u)) = 0u;
    ep_set_stat_both(0u, USB_EP_STAT_VALID, USB_EP_STAT_VALID);
}

void usb_ctl_receive(uint8_t *buf, uint16_t len, usb_out_done_fn done)
{
    s_ctl.out_active = 1u;
    s_ctl.out_buf = buf;
    s_ctl.out_len = len;
    s_ctl.out_got = 0u;
    s_ctl.out_done = done;
    usb_ep_set_stat_rx(0u, USB_EP_STAT_VALID);
}

uint8_t usb_configuration(void)
{
    return s_config;
}

static int ctl_standard_request(const struct usb_setup *s)
{
    const uint8_t *data;
    uint16_t len;

    switch (s->bRequest) {
    case USB_REQ_GET_STATUS:
        s_reply[0] = 0u;
        s_reply[1] = 0u;
        usb_ctl_reply(s_reply, 2u);
        return 1;

    case USB_REQ_CLEAR_FEATURE:
        if ((s->bmRequestType & USB_RT_RECIP_MASK) == USB_RT_RECIP_ENDPOINT &&
            s->wValue == USB_FEATURE_ENDPOINT_HALT && s_config != 0u &&
            (s->wIndex & 0x0Fu) != 0u && s_role->clear_halt != 0)
            s_role->clear_halt(s->wIndex & 0x0Fu);
        usb_ctl_ack();
        return 1;

    case USB_REQ_SET_FEATURE:
        usb_ctl_ack();
        return 1;

    case USB_REQ_SET_ADDRESS:
        s_ctl.addr = (uint8_t)(s->wValue & USB_DADDR_ADD_Msk);
        s_ctl.addr_pending = 1u;
        usb_ctl_ack();
        return 1;

    case USB_REQ_GET_DESCRIPTOR:
        if (!s_role->descriptor_req(s, &data, &len))
            return 0;
        usb_ctl_reply(data, len);
        return 1;

    case USB_REQ_GET_CONFIGURATION:
        s_reply[0] = s_config;
        usb_ctl_reply(s_reply, 1u);
        return 1;

    case USB_REQ_SET_CONFIGURATION:
        s_config = (uint8_t)(s->wValue & 0xFFu);
        s_role->set_configuration(s_config);
        usb_ctl_ack();
        return 1;

    case USB_REQ_GET_INTERFACE:
        s_reply[0] = 0u;
        usb_ctl_reply(s_reply, 1u);
        return 1;

    case USB_REQ_SET_INTERFACE:
        if (s->wValue != 0u)
            return 0;
        usb_ctl_ack();
        return 1;

    default:
        return 0;
    }
}

static void ctl_on_setup(void)
{
    uint8_t raw[8];
    struct usb_setup *s = &s_ctl.setup;
    int ok;

    usb_pma_load(USB_PMA_EP0_RX, raw, 8u);
    usb_ep_clear_ctr_rx(0u);

    /* A new SETUP cancels whatever stage was in progress. */
    s_ctl.in_active = 0u;
    s_ctl.in_left = 0u;
    s_ctl.in_short = 0u;
    s_ctl.in_more = 0u;
    s_ctl.out_active = 0u;
    ep_set_stat_both(0u, USB_EP_STAT_NAK, USB_EP_STAT_NAK);

    s->bmRequestType = raw[0];
    s->bRequest = raw[1];
    s->wValue = (uint16_t)(raw[2] | (raw[3] << 8));
    s->wIndex = (uint16_t)(raw[4] | (raw[5] << 8));
    s->wLength = (uint16_t)(raw[6] | (raw[7] << 8));

    switch (s->bmRequestType & USB_RT_TYPE_MASK) {
    case USB_RT_TYPE_STANDARD:
        ok = ctl_standard_request(s);
        break;
    case USB_RT_TYPE_CLASS:
        ok = (s_role->class_req != 0) ? s_role->class_req(s) : 0;
        break;
    case USB_RT_TYPE_VENDOR:
        ok = (s_role->vendor_req != 0) ? s_role->vendor_req(s) : 0;
        break;
    default:
        ok = 0;
        break;
    }
    if (!ok)
        ctl_halt();
}

/* CTR_RX on EP0 without SETUP: OUT data packet or status OUT. */
static void ctl_on_out(void)
{
    unsigned n = usb_ep_rx_count(0u);

    if (!s_ctl.out_active) {
        /* Status stage of an IN transfer. */
        usb_ep_clear_ctr_rx(0u);
        s_ctl.in_active = 0u;
        usb_ep_set_stat_rx(0u, USB_EP_STAT_VALID);
        return;
    }

    {
        unsigned room = (unsigned)(s_ctl.out_len - s_ctl.out_got);
        unsigned take = (n < room) ? n : room;
        usb_pma_load(USB_PMA_EP0_RX, s_ctl.out_buf + s_ctl.out_got, take);
        s_ctl.out_got = (uint16_t)(s_ctl.out_got + take);
    }
    usb_ep_clear_ctr_rx(0u);

    if (s_ctl.out_got >= s_ctl.out_len || n < KM_USB_EP0_SIZE) {
        s_ctl.out_active = 0u;
        if (s_ctl.out_done(s_ctl.out_buf, s_ctl.out_got))
            usb_ctl_ack();
        else
            ctl_halt();
    } else {
        usb_ep_set_stat_rx(0u, USB_EP_STAT_VALID);
    }
}

/* CTR_TX on EP0: an IN packet went out. */
static void ctl_on_in(void)
{
    if (s_ctl.addr_pending) {
        s_ctl.addr_pending = 0u;
        USB->DADDR = USB_DADDR_EF | s_ctl.addr;
    }
    if (!s_ctl.in_active)
        return;
    if (s_ctl.in_more) {
        ctl_next_in();
    } else {
        /* Last data packet done: wait for the status OUT. */
        s_ctl.in_active = 0u;
        usb_ep_set_stat_rx(0u, USB_EP_STAT_VALID);
    }
}

static void ctl_on_event(uint32_t ep_reg)
{
    if ((ep_reg & USB_EPR_CTR_TX) != 0u) {
        usb_ep_clear_ctr_tx(0u);
        ctl_on_in();
    }
    if ((ep_reg & USB_EPR_CTR_RX) != 0u) {
        if ((ep_reg & USB_EPR_SETUP) != 0u)
            ctl_on_setup();
        else
            ctl_on_out();
    }
}

/* ------------------------------------------------------------------ */
/* Bus reset, init, poll                                               */
/* ------------------------------------------------------------------ */
static void engine_bus_reset(void)
{
    unsigned ep;

    USB->BTABLE = 0u;
    for (ep = 1u; ep < 8u; ep++)
        usb_bt_set(ep, 0u, 0u, 0u);
    usb_bt_set(0u, USB_PMA_EP0_TX, USB_PMA_EP0_RX, USB_COUNT_RX_64B);

    s_config = 0u;
    s_ctl.in_active = 0u;
    s_ctl.in_left = 0u;
    s_ctl.in_short = 0u;
    s_ctl.in_more = 0u;
    s_ctl.out_active = 0u;
    s_ctl.addr_pending = 0u;

    s_role->reset_hook();

    usb_ep_init(0u, USB_EP_TYPE_CONTROL, USB_EP_STAT_VALID, USB_EP_STAT_NAK);
    USB->DADDR = USB_DADDR_EF;            /* enabled, address 0 */
}

void usb_init(const struct usb_role *role)
{
    volatile unsigned i;

    s_role = role;
    RCC->APB1ENR |= RCC_APB1ENR_USBEN;
    USB->CNTR = USB_CNTR_FRES;            /* power up, held in reset */
    for (i = 0; i < 1000u; i++) {
    }
    USB->CNTR = 0u;                       /* run, no interrupt sources */
    USB->ISTR = 0u;
}

void usb_poll(void)
{
    uint32_t isr_snap = USB->ISTR;
    uint32_t events;
    unsigned round;

    if ((isr_snap & USB_ISTR_RESET) != 0u) {
        USB->ISTR = ~USB_ISTR_RESET;
        engine_bus_reset();
    }

    if (s_role->bus_events != 0)
        s_role->bus_events(isr_snap);
    events = isr_snap & (USB_ISTR_PMAOVR | USB_ISTR_ERR | USB_ISTR_WKUP |
                     USB_ISTR_SUSP | USB_ISTR_SOF | USB_ISTR_ESOF);
    if (events != 0u)
        USB->ISTR = ~events;

    for (round = 0; round < 16u; round++) {
        uint32_t now_istr = USB->ISTR;
        unsigned ep;

        if ((now_istr & USB_ISTR_CTR) == 0u)
            break;
        ep = now_istr & USB_ISTR_EP_ID_Msk;
        if (ep == 0u) {
            ctl_on_event(EPR(0u));
        } else if (s_role->endpoint_event != 0) {
            s_role->endpoint_event(ep, EPR(ep));
        } else {
            uint32_t r = EPR(ep);
            EPR(ep) = r & USB_EPR_RW_KEEP;     /* clear both CTR bits */
        }
    }
}
