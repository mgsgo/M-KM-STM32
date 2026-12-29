/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * usbd.c - polled USB device core for the STM32F103 USB peripheral.
 *
 * Only EP0 (control, 64 bytes) exists. Packet memory layout (USB-side byte
 * offsets): buffer table at 0, EP0 TX buffer at 0x40, EP0 RX buffer at 0x80.
 *
 * USB_EP0R is never written with a read-modify-write of the toggle fields:
 * every write is composed by ep0_write() so that CTR bits are kept (written
 * as 1) unless they are being cleared and STAT/DTOG fields change only where
 * a change is wanted (RM0008 "toggle on write 1").
 */
#include "usbd.h"
#include "desc.h"
#include "mcu_regs.h"
#include "usb_ids.h"

#define PMA_EP0_TX   0x40u
#define PMA_EP0_RX   0x80u

#define STAT_KEEP    0xFFu

#define REQ_GET_STATUS        0u
#define REQ_CLEAR_FEATURE     1u
#define REQ_SET_FEATURE       3u
#define REQ_SET_ADDRESS       5u
#define REQ_GET_DESCRIPTOR    6u
#define REQ_GET_CONFIGURATION 8u
#define REQ_SET_CONFIGURATION 9u
#define REQ_GET_INTERFACE     10u
#define REQ_SET_INTERFACE     11u

static usb_setup_t setup_pkt;

/* IN data stage. in_short: the reply is shorter than wLength, so a packet
 * of full size must be followed by more (data or a zero-length packet). */
static const uint8_t *in_cursor;
static uint16_t in_remaining;
static uint8_t  in_short;
static uint8_t  in_more;            /* another IN packet follows the loaded one */
static uint8_t  in_busy;

/* OUT data stage */
static uint8_t *out_dest;
static uint16_t out_expect;
static uint16_t out_count;
static uint8_t  out_busy;

static uint8_t  addr_pending;      /* bit 7 set = an address is waiting */
static uint8_t  config_value;

static const uint8_t two_zero_bytes[2] = { 0, 0 };

/* ---- EP0 register access ----------------------------------------------- */

/* Write USB_EP0R: clear the CTR flags given in `clear`, move STAT_RX/STAT_TX
 * to the requested values (STAT_KEEP = leave unchanged). */
static void ep0_write(uint32_t clear, uint8_t rx, uint8_t tx)
{
    uint32_t r = USB->EPR[0];
    uint32_t w = (r & USB_EPR_RW_KEEP) |
                 ((USB_EPR_CTR_RX | USB_EPR_CTR_TX) & ~clear);

    if (rx != STAT_KEEP)
        w |= (r ^ ((uint32_t)rx << USB_EPR_STAT_RX_Pos)) & USB_EPR_STAT_RX_Msk;
    if (tx != STAT_KEEP)
        w |= (r ^ ((uint32_t)tx << USB_EPR_STAT_TX_Pos)) & USB_EPR_STAT_TX_Msk;
    USB->EPR[0] = w;
}

/* Packet memory is addressed in 16-bit cells; byte k of a buffer is the low
 * (even k) or high (odd k) half of cell k/2. */
static void pma_put_bytes(unsigned off, const uint8_t *src, unsigned n)
{
    unsigned cells = (n + 1u) >> 1;

    for (unsigned k = 0u; k < cells; k++) {
        unsigned at = k << 1;
        uint32_t cell = src[at];

        if (at + 1u != n)                   /* an odd tail byte has no partner */
            cell |= (uint32_t)src[at + 1u] << 8;
        USB_PMA_HWORD(off + at) = cell;
    }
}

static void pma_get_bytes(unsigned off, uint8_t *dst, unsigned n)
{
    for (unsigned at = 0u; at < n; at++) {
        uint32_t cell = USB_PMA_HWORD(off + (at & ~1u));

        dst[at] = (uint8_t)((at & 1u) ? (cell >> 8) : cell);
    }
}

/* ---- Data stage helpers ------------------------------------------------ */

/* Copy the next IN packet (at most one EP0 buffer) into packet memory and
 * hand it to the hardware. A packet of full size that ends a short reply
 * needs a zero-length packet after it; that decision is taken here, when
 * the size of each packet is known. */
static void in_load_packet(void)
{
    uint16_t n = in_remaining;

    if (n > KM_USB_EP0_SIZE)
        n = KM_USB_EP0_SIZE;
    pma_put_bytes(PMA_EP0_TX, in_cursor, n);
    USB_PMA_HWORD(USB_BT_COUNT_TX(0)) = n;
    in_cursor += n;
    in_remaining = (uint16_t)(in_remaining - n);
    in_more = (in_remaining != 0u) ||
              (in_short && n == KM_USB_EP0_SIZE);
    /* With the last packet loaded, the host's status OUT must be accepted. */
    ep0_write(0u, in_more ? STAT_KEEP : USB_EP_STAT_VALID, USB_EP_STAT_VALID);
}

void ctl_send(const void *data, uint16_t len)
{
    uint16_t asked = setup_pkt.wLength;

    in_cursor = (const uint8_t *)data;
    in_remaining = (len < asked) ? len : asked;
    in_short = (in_remaining < asked) ? 1u : 0u;
    in_busy = 1u;
    in_load_packet();
}

void ctl_ack(void)
{
    USB_PMA_HWORD(USB_BT_COUNT_TX(0)) = 0u;
    ep0_write(0u, USB_EP_STAT_VALID, USB_EP_STAT_VALID);
}

void ctl_stall(void)
{
    ep0_write(0u, USB_EP_STAT_STALL, USB_EP_STAT_STALL);
}

void ctl_receive(uint8_t *buf, uint16_t len)
{
    out_dest = buf;
    out_expect = len;
    out_count = 0u;
    out_busy = 1u;
    ep0_write(0u, USB_EP_STAT_VALID, STAT_KEEP);
}

/* ---- Standard and vendor requests -------------------------------------- */

static void handle_standard(const usb_setup_t *req)
{
    desc_ref_t d;

    switch (req->bRequest) {
    case REQ_GET_STATUS:
        ctl_send(two_zero_bytes, 2u);
        break;
    case REQ_CLEAR_FEATURE:
    case REQ_SET_FEATURE:
        ctl_ack();
        break;
    case REQ_SET_ADDRESS:
        /* DADDR changes only after the status stage has completed. */
        addr_pending = (uint8_t)(0x80u | (req->wValue & 0x7Fu));
        ctl_ack();
        break;
    case REQ_GET_DESCRIPTOR:
        if (desc_lookup((uint8_t)(req->wValue >> 8), (uint8_t)req->wValue, &d))
            ctl_send(d.data, d.len);
        else
            ctl_stall();
        break;
    case REQ_GET_CONFIGURATION:
        ctl_send(&config_value, 1u);
        break;
    case REQ_SET_CONFIGURATION:
        config_value = (uint8_t)req->wValue;
        ctl_ack();
        break;
    case REQ_GET_INTERFACE:
        ctl_send(two_zero_bytes, 1u);
        break;
    case REQ_SET_INTERFACE:
        if (req->wValue == 0u)
            ctl_ack();
        else
            ctl_stall();
        break;
    default:
        ctl_stall();
        break;
    }
}

static void handle_vendor(const usb_setup_t *req)
{
    if (req->bmRequestType == KM_USB_MSOS20_REQTYPE &&
        req->bRequest == KM_USB_MSOS20_VENDOR_CODE &&
        req->wIndex == KM_USB_MSOS20_DESC_INDEX) {
        desc_ref_t d = desc_msos20_set();
        ctl_send(d.data, d.len);
    } else {
        ctl_stall();
    }
}

/* ---- Event handlers ---------------------------------------------------- */

static void evt_setup(void)
{
    uint8_t raw[8];

    pma_get_bytes(PMA_EP0_RX, raw, 8u);
    /* Clear CTR_RX; hold both directions in NAK until a reply is chosen. */
    ep0_write(USB_EPR_CTR_RX, USB_EP_STAT_NAK, USB_EP_STAT_NAK);

    setup_pkt.bmRequestType = raw[0];
    setup_pkt.bRequest = raw[1];
    setup_pkt.wValue  = (uint16_t)(raw[2] | (raw[3] << 8));
    setup_pkt.wIndex  = (uint16_t)(raw[4] | (raw[5] << 8));
    setup_pkt.wLength = (uint16_t)(raw[6] | (raw[7] << 8));

    in_busy = 0u;
    in_remaining = 0u;
    in_more = 0u;
    in_short = 0u;
    out_busy = 0u;

    switch ((setup_pkt.bmRequestType >> 5) & 3u) {
    case 0u: handle_standard(&setup_pkt); break;
    case 1u: dfu_on_class_request(&setup_pkt); break;
    case 2u: handle_vendor(&setup_pkt); break;
    default: ctl_stall(); break;
    }
}

static void evt_data_out(void)
{
    uint16_t n = (uint16_t)(USB_PMA_HWORD(USB_BT_COUNT_RX(0)) & USB_COUNT_RX_CNT_Msk);

    if (out_busy) {
        uint16_t room = (uint16_t)(out_expect - out_count);
        uint16_t take = (n < room) ? n : room;

        pma_get_bytes(PMA_EP0_RX, out_dest + out_count, take);
        out_count = (uint16_t)(out_count + take);
        if (out_count >= out_expect || n < KM_USB_EP0_SIZE) {
            ep0_write(USB_EPR_CTR_RX, STAT_KEEP, STAT_KEEP);
            out_busy = 0u;
            dfu_on_data_out(out_dest, out_count);
        } else {
            ep0_write(USB_EPR_CTR_RX, USB_EP_STAT_VALID, STAT_KEEP);
        }
    } else {
        /* Status stage of an IN transfer (or a stray OUT): accept, re-arm. */
        in_busy = 0u;
        in_remaining = 0u;
        in_more = 0u;
        in_short = 0u;
        ep0_write(USB_EPR_CTR_RX, USB_EP_STAT_VALID, STAT_KEEP);
    }
}

static void evt_data_in(void)
{
    if (addr_pending != 0u) {
        USB->DADDR = addr_pending;      /* EF | address */
        addr_pending = 0u;
    }
    if (in_busy) {
        if (in_more)
            in_load_packet();
        else
            in_busy = 0u;
    }
}

static void evt_bus_reset(void)
{
    uint32_t r;

    USB->BTABLE = 0u;
    USB_PMA_HWORD(USB_BT_ADDR_TX(0))  = PMA_EP0_TX;
    USB_PMA_HWORD(USB_BT_COUNT_TX(0)) = 0u;
    USB_PMA_HWORD(USB_BT_ADDR_RX(0))  = PMA_EP0_RX;
    USB_PMA_HWORD(USB_BT_COUNT_RX(0)) = USB_COUNT_RX_64B;

    /* CONTROL, address 0, RX VALID, TX NAK, both data toggles 0, CTR clear. */
    r = USB->EPR[0];
    USB->EPR[0] = USB_EP_TYPE_CONTROL |
        ((r ^ ((uint32_t)USB_EP_STAT_VALID << USB_EPR_STAT_RX_Pos)) & USB_EPR_STAT_RX_Msk) |
        ((r ^ ((uint32_t)USB_EP_STAT_NAK << USB_EPR_STAT_TX_Pos)) & USB_EPR_STAT_TX_Msk) |
        (r & (USB_EPR_DTOG_RX | USB_EPR_DTOG_TX));
    USB->DADDR = USB_DADDR_EF;

    config_value = 0u;
    addr_pending = 0u;
    in_busy = 0u;
    in_remaining = 0u;
    in_more = 0u;
    in_short = 0u;
    out_busy = 0u;

    dfu_on_bus_reset();
}

/* ---- Public ------------------------------------------------------------ */

void ctl_engine_start(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_USBEN;
    USB->CNTR = USB_CNTR_FRES;                     /* PDWN cleared */
    for (volatile unsigned i = 0u; i < 1000u; i++) {
    }
    USB->CNTR = 0u;                                /* polled, no IRQ sources */
    USB->ISTR = 0u;
}

void ctl_engine_service(void)
{
    const uint32_t noise = USB_ISTR_PMAOVR | USB_ISTR_ERR | USB_ISTR_WKUP |
                           USB_ISTR_SUSP | USB_ISTR_SOF | USB_ISTR_ESOF;
    uint32_t isr_snap = USB->ISTR;

    if ((isr_snap & USB_ISTR_RESET) != 0u) {
        USB->ISTR = 0xFFFFu & ~USB_ISTR_RESET;
        evt_bus_reset();
    }
    if ((isr_snap & noise) != 0u)
        USB->ISTR = 0xFFFFu & ~(isr_snap & noise);

    for (unsigned round = 0u; round < 8u && (USB->ISTR & USB_ISTR_CTR) != 0u; round++) {
        uint32_t ep_reg = USB->EPR[0];

        if ((ep_reg & USB_EPR_CTR_TX) != 0u) {
            ep0_write(USB_EPR_CTR_TX, STAT_KEEP, STAT_KEEP);
            evt_data_in();
        }
        if ((ep_reg & USB_EPR_CTR_RX) != 0u) {
            if ((ep_reg & USB_EPR_SETUP) != 0u)
                evt_setup();
            else
                evt_data_out();
        }
    }
}
