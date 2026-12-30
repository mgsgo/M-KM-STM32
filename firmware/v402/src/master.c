/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * master.c - MASTER role platform part: vendor USB interface (WinUSB, bulk
 * EP 0x01 OUT / EP 0x82 IN), the XVC JTAG interface on J10 (xvc.h, off until
 * the PC bridge enables it), UART links to SLAVE1..3, target buttons, LED
 * and the main loop (docs/spec/05). The decisions live in master_logic.c.
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "board_pins.h"
#include "usb_ids.h"
#include "version.h"
#include "wire_protocol.h"
#include "clock.h"
#include "board.h"
#include "uart.h"
#include "link.h"
#include "serial_no.h"
#include "usb_core.h"
#include "usb_desc.h"
#include "master_logic.h"
#include "roles.h"
#include "xvc.h"
#include "display.h"

/* Packet memory layout (05 section 10.2) */
#define PMA_EP1_RX  0xC0u
#define PMA_EP2_TX  0x100u

#define EP_OUT_NUM  (KM_USB_MASTER_EP_OUT & 0x0Fu)   /* 1 */
#define EP_IN_NUM   (KM_USB_MASTER_EP_IN & 0x0Fu)    /* 2 */

static struct master_state s_m;
static struct km_parser s_host_parser;
static struct km_parser s_port_parser[SERPORT_COUNT];

static uint8_t s_in_busy;     /* EP2 IN transfer in flight */
static uint8_t s_out_paused;  /* EP1 left NAKing for flow control */

/* ------------------------------------------------------------------ */
/* Hooks for master_logic.c                                            */
/* ------------------------------------------------------------------ */
int ml_io_uart_frame(unsigned n, uint8_t type, const uint8_t *payload,
                     unsigned len)
{
    return link_send(n - 1u, type, payload, len);
}

void ml_io_tx_gate(unsigned n, int on)
{
    serport_gate(n - 1u, on);
}

/* ------------------------------------------------------------------ */
/* USB role                                                            */
/* ------------------------------------------------------------------ */
static void ep_out_arm(void)
{
    usb_ep_init(EP_OUT_NUM, USB_EP_TYPE_BULK, USB_EP_STAT_VALID,
                USB_EP_STAT_DISABLED);
}

static void ep_in_arm(void)
{
    usb_ep_init(EP_IN_NUM, USB_EP_TYPE_BULK, USB_EP_STAT_DISABLED,
                USB_EP_STAT_NAK);
}

static void m_bus_reset(void)
{
    usb_bt_set(EP_OUT_NUM, 0u, PMA_EP1_RX, USB_COUNT_RX_64B);
    usb_bt_set(EP_IN_NUM, PMA_EP2_TX, 0u, 0u);
    s_in_busy = 0u;
    s_out_paused = 0u;
    xvc_usb_reset();
}

static void m_set_configuration(uint8_t value)
{
    if (value != 0u) {
        ep_out_arm();
        ep_in_arm();
    } else {
        usb_ep_init(EP_OUT_NUM, USB_EP_TYPE_BULK, USB_EP_STAT_DISABLED,
                    USB_EP_STAT_DISABLED);
        usb_ep_init(EP_IN_NUM, USB_EP_TYPE_BULK, USB_EP_STAT_DISABLED,
                    USB_EP_STAT_DISABLED);
    }
    s_out_paused = 0u;
    s_in_busy = 0u;
    xvc_usb_configure(value != 0u);
}

static void m_clear_halt(unsigned ep)
{
    if (ep == EP_OUT_NUM) {
        ep_out_arm();
        s_out_paused = 0u;
    } else if (ep == EP_IN_NUM) {
        ep_in_arm();
        s_in_busy = 0u;
    } else {
        (void)xvc_usb_clear_halt(ep);
    }
}

static int m_get_descriptor(const struct usb_setup *s, const uint8_t **data,
                            uint16_t *len)
{
    uint8_t type = (uint8_t)(s->wValue >> 8);
    uint8_t index = (uint8_t)(s->wValue & 0xFFu);

    switch (type) {
    case 0x01:
        *data = usbd_master_device;
        *len = sizeof usbd_master_device;
        return 1;
    case 0x02:
        *data = usbd_master_config;
        *len = sizeof usbd_master_config;
        return 1;
    case 0x03:
        switch (index) {
        case KM_USB_STR_IDX_LANGID:
            *data = usbd_str_langid;
            *len = sizeof usbd_str_langid;
            return 1;
        case KM_USB_STR_IDX_MANUFACTURER:
            *data = usbd_str_manufacturer;
            *len = sizeof usbd_str_manufacturer;
            return 1;
        case KM_USB_STR_IDX_PRODUCT:
            *data = usbd_str_product_master;
            *len = sizeof usbd_str_product_master;
            return 1;
        case KM_USB_STR_IDX_MASTER_IF_KM:
            *data = usbd_str_master_if_km;
            *len = sizeof usbd_str_master_if_km;
            return 1;
        case KM_USB_STR_IDX_MASTER_IF_XVC:
            *data = usbd_str_master_if_xvc;
            *len = sizeof usbd_str_master_if_xvc;
            return 1;
        case KM_USB_STR_IDX_SERIAL:
            *data = g_serial_desc;
            *len = sizeof g_serial_desc;
            return 1;
        default:
            return 0;
        }
    case 0x0F:
        *data = usbd_master_bos;
        *len = sizeof usbd_master_bos;
        return 1;
    default:
        return 0;
    }
}

static int m_vendor_request(const struct usb_setup *s)
{
    if (s->bmRequestType == KM_USB_MSOS20_REQTYPE &&
        s->bRequest == KM_USB_MSOS20_VENDOR_CODE &&
        s->wIndex == KM_USB_MSOS20_DESC_INDEX) {
        usb_ctl_reply(usbd_master_msos20, sizeof usbd_master_msos20);
        return 1;
    }
    return 0;
}

static int serports_have_room(void)
{
    unsigned ch;
    for (ch = 0; ch < SERPORT_COUNT; ch++) {
        if (serport_space(ch) < KM_UART_TX_MIN_FREE)
            return 0;
    }
    return 1;
}

static void host_bytes(const uint8_t *data, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++) {
        if (km_parser_feed(&s_host_parser, data[i]))
            ml_host_frame(&s_m, ms_now(), s_host_parser.type,
                          s_host_parser.payload, s_host_parser.len);
    }
}

static void m_endpoint_event(unsigned ep, uint32_t ep_reg)
{
    if (ep == EP_OUT_NUM && (ep_reg & USB_EPR_CTR_RX) != 0u) {
        uint8_t buf[KM_USB_MASTER_EP_SIZE];
        unsigned n = usb_ep_rx_count(EP_OUT_NUM);

        if (n > KM_USB_MASTER_EP_SIZE)
            n = KM_USB_MASTER_EP_SIZE;
        usb_pma_load(PMA_EP1_RX, buf, n);
        usb_ep_clear_ctr_rx(EP_OUT_NUM);
        host_bytes(buf, n);

        /* Flow control: accept the next packet only when every UART can
         * take a full re-encoded packet. */
        if (serports_have_room())
            usb_ep_set_stat_rx(EP_OUT_NUM, USB_EP_STAT_VALID);
        else
            s_out_paused = 1u;
    } else if (ep == EP_IN_NUM && (ep_reg & USB_EPR_CTR_TX) != 0u) {
        usb_ep_clear_ctr_tx(EP_IN_NUM);
        s_in_busy = 0u;
    } else if (!xvc_usb_ep_event(ep, ep_reg)) {
        if ((ep_reg & USB_EPR_CTR_RX) != 0u)
            usb_ep_clear_ctr_rx(ep);
        if ((ep_reg & USB_EPR_CTR_TX) != 0u)
            usb_ep_clear_ctr_tx(ep);
    }
}

static const struct usb_role s_master_usb = {
    m_bus_reset,
    m_set_configuration,
    m_clear_halt,
    m_get_descriptor,
    0,                      /* class requests: STALL */
    m_vendor_request,
    m_endpoint_event,
    0,                      /* no suspend tracking */
};

/* Offer one MASTER_REPORT frame to EP 0x82, alone in its packet. */
static int offer_master_report(void)
{
    uint8_t rec[KM_STATUS_SIZE];
    uint8_t frame[KM_FRAME_MAX_SIZE];
    size_t n;

    if (usb_configuration() == 0u || s_in_busy)
        return 0;
    ml_build_status(&s_m, rec, KM_FW_VERSION);
    n = km_frame_encode(frame, KM_T_MASTER_REPORT, rec, KM_STATUS_SIZE);
    s_in_busy = 1u;
    usb_ep_transmit(EP_IN_NUM, PMA_EP2_TX, frame, (unsigned)n);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Target keys (push buttons, active low with pull-up)                 */
/* ------------------------------------------------------------------ */
struct push_key {
    uint8_t pin;
    uint8_t level;       /* last sampled level, 1 = released */
    uint8_t accepted;    /* level that has been steady for the settle time */
    uint32_t since;      /* ms tick of the last level change */
};

static struct push_key s_keys[4] = {
    { KM_PIN_BTN_PCA,    1u, 1u, 0u },   /* target 0 */
    { KM_PIN_BTN_SLAVE1, 1u, 1u, 0u },
    { KM_PIN_BTN_SLAVE2, 1u, 1u, 0u },
    { KM_PIN_BTN_SLAVE3, 1u, 1u, 0u },
};

static void keys_init(void)
{
    unsigned i;
    for (i = 0; i < 4u; i++)
        gpio_input_pullup(GPIOB, s_keys[i].pin);
}

static void keys_scan(uint32_t now)
{
    uint32_t port = GPIOB->IDR;
    unsigned t;

    for (t = 0; t < 4u; t++) {
        struct push_key *k = &s_keys[t];
        uint8_t level = (uint8_t)((port >> k->pin) & 1u);

        if (level != k->level) {          /* still bouncing: restart timer */
            k->level = level;
            k->since = now;
            continue;
        }
        if (level == k->accepted ||
            (uint32_t)(now - k->since) < KM_KEY_SETTLE_MS)
            continue;
        k->accepted = level;
        if (level == 0u)
            ml_button(&s_m, now, t);      /* a press selects target t */
    }
}

/* ------------------------------------------------------------------ */
/* Main loop                                                           */
/* ------------------------------------------------------------------ */
static void on_slave_frame(unsigned ch, const struct km_parser *f)
{
    ml_slave_frame(&s_m, ms_now(), ch + 1u, f->type, f->payload, f->len);
}

static void tasks_1ms(uint32_t now)
{
    board_double_tap_task(now);
    keys_scan(now);
    ml_tick(&s_m, now);

    if (s_m.status_request && offer_master_report())
        s_m.status_request = 0u;

    if (ml_boot_due(&s_m, now) || xvc_bl_requested()) {
        ml_all_up_everywhere();
        clk_wait_ms(KM_BOOT_ENTRY_ALLUP_WAIT_MS);
        xvc_enable(0);
        board_enter_bootloader();
    }

    led_set(ml_led_lit(&s_m, now));
}

void master_run(void)
{
    unsigned ch;
    uint32_t last_tick;

    ml_init(&s_m);
    km_parser_init(&s_host_parser);

    keys_init();
    for (ch = 0; ch < SERPORT_COUNT; ch++) {
        km_parser_init(&s_port_parser[ch]);
        serport_open(ch);                 /* TX gated off until heard */
    }

    sn_load();
    xvc_init(clock_sysclk_hz());
    display_test();                       /* OLED + LCD test pictures, about 1 s */
    usb_init(&s_master_usb);

    last_tick = ms_now();
    for (;;) {
        uint32_t now;

        usb_poll();
        xvc_poll();
        if (s_out_paused && usb_configuration() != 0u && serports_have_room()) {
            s_out_paused = 0u;
            usb_ep_set_stat_rx(EP_OUT_NUM, USB_EP_STAT_VALID);
        }

        for (ch = 0; ch < SERPORT_COUNT; ch++)
            link_drain(ch, &s_port_parser[ch], on_slave_frame);

        now = ms_now();
        if (now != last_tick) {
            last_tick = now;
            tasks_1ms(now);
        }
    }
}
