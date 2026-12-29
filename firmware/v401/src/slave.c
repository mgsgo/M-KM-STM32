/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * slave.c - SLAVE role: HID composite device (boot keyboard, boot mouse,
 * consumer control + vendor feature report), report queues, UART link to
 * the MASTER with probing and back-power protection (docs/spec/06).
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
#include "hid_queue.h"
#include "roles.h"

#define LINK_CH      0u          /* USART1 */
#define HID_IFACES   3u

/* Packet memory layout (06 section 7.2) */
#define PMA_EP1_TX   0xC0u
#define PMA_EP2_TX   0xD0u
#define PMA_EP3_TX   0xE0u

#define EP_KBD       (KM_USB_SLAVE_EP_KBD & 0x0Fu)     /* 1 */
#define EP_MOUSE     (KM_USB_SLAVE_EP_MOUSE & 0x0Fu)   /* 2 */
#define EP_MISC      (KM_USB_SLAVE_EP_MISC & 0x0Fu)    /* 3 */

/* HID class requests */
#define HID_GET_REPORT   0x01u
#define HID_GET_IDLE     0x02u
#define HID_GET_PROTOCOL 0x03u
#define HID_SET_REPORT   0x09u
#define HID_SET_IDLE     0x0Au
#define HID_SET_PROTOCOL 0x0Bu

#define HID_RT_INPUT     1u
#define HID_RT_OUTPUT    2u
#define HID_RT_FEATURE   3u

#define HID_PROTOCOL_BOOT   0u
#define HID_PROTOCOL_REPORT 1u

static const uint16_t s_ep_pma[4] = { 0u, PMA_EP1_TX, PMA_EP2_TX, PMA_EP3_TX };

/* ---- link / role state --------------------------------------------- */
static struct hidq s_q;
static struct km_parser s_parser;

static uint8_t s_master_link;     /* link to the MASTER considered up */
static uint8_t s_selected;        /* last LINK_BEAT said "you are target" */
static uint32_t s_last_rx;
static uint32_t s_last_status;
static uint8_t s_pc_leds;         /* last keyboard LED output from the PC */

static uint8_t s_boot_pending;
static uint32_t s_boot_time;

static uint8_t s_back_pending;    /* back-to-PC-A request active */
static uint32_t s_back_deadline;

static uint8_t s_traffic_seen;
static uint32_t s_traffic_time;

/* ---- USB HID state ---------------------------------------------------- */
static uint8_t s_protocol[HID_IFACES];
static uint8_t s_idle[HID_IFACES];
static uint8_t s_suspended;
static uint8_t s_busy[4];          /* index = endpoint number */
static uint8_t s_sent_kbd[HIDQ_KBD_LEN];
static uint16_t s_sent_consumer;

static uint8_t s_ctl_buf[KM_USB_EP0_SIZE];   /* GET_REPORT replies, SET_REPORT data */
static uint8_t s_set_report_iface;
static uint8_t s_set_report_type;

static uint8_t own_status_flags(void)
{
    uint8_t f = 0u;
    if (usb_configuration() != 0u)
        f |= KM_SF_ENUMERATED;
    if (s_suspended)
        f |= KM_SF_SUSPENDED;
    if (s_master_link)
        f |= KM_SF_MASTER_SEEN;
    return f;
}

static void schedule_boot(uint32_t now)
{
    if (!s_boot_pending) {
        s_boot_pending = 1u;
        s_boot_time = now;
    }
}

static void start_back_to_pc_a(uint32_t now)
{
    s_back_pending = 1u;
    s_back_deadline = now + KM_BACK_TO_PCA_WINDOW_MS;
}

/* ------------------------------------------------------------------ */
/* USB role                                                            */
/* ------------------------------------------------------------------ */
static void hid_ep_init(unsigned ep, int enabled)
{
    usb_ep_init(ep, USB_EP_TYPE_INTERRUPT, USB_EP_STAT_DISABLED,
                enabled ? USB_EP_STAT_NAK : USB_EP_STAT_DISABLED);
    s_busy[ep] = 0u;
}

static void s_bus_reset(void)
{
    unsigned i;

    usb_bt_set(EP_KBD, PMA_EP1_TX, 0u, 0u);
    usb_bt_set(EP_MOUSE, PMA_EP2_TX, 0u, 0u);
    usb_bt_set(EP_MISC, PMA_EP3_TX, 0u, 0u);
    for (i = 0; i < HID_IFACES; i++) {
        s_protocol[i] = HID_PROTOCOL_REPORT;
        s_idle[i] = 0u;
    }
    s_suspended = 0u;
    for (i = 0; i < 4u; i++)
        s_busy[i] = 0u;
}

static void s_set_configuration(uint8_t value)
{
    hid_ep_init(EP_KBD, value != 0u);
    hid_ep_init(EP_MOUSE, value != 0u);
    hid_ep_init(EP_MISC, value != 0u);
}

static void s_clear_halt(unsigned ep)
{
    if (ep >= EP_KBD && ep <= EP_MISC)
        hid_ep_init(ep, 1);
}

static int s_get_descriptor(const struct usb_setup *s, const uint8_t **data,
                            uint16_t *len)
{
    uint8_t type = (uint8_t)(s->wValue >> 8);
    uint8_t index = (uint8_t)(s->wValue & 0xFFu);

    if (s->bmRequestType == 0x81u) {           /* recipient interface */
        if (s->wIndex >= HID_IFACES)
            return 0;
        if (type == 0x22u) {
            switch (s->wIndex) {
            case 0:
                *data = usbd_hid_report_kbd;
                *len = sizeof usbd_hid_report_kbd;
                return 1;
            case 1:
                *data = usbd_hid_report_mouse;
                *len = sizeof usbd_hid_report_mouse;
                return 1;
            default:
                *data = usbd_hid_report_misc;
                *len = sizeof usbd_hid_report_misc;
                return 1;
            }
        }
        if (type == 0x21u) {
            *data = &usbd_slave_config[DESC_SLAVE_HID_OFFSET(s->wIndex)];
            *len = DESC_HID_CLASS_LEN;
            return 1;
        }
        return 0;
    }

    if ((s->bmRequestType & USB_RT_RECIP_MASK) != USB_RT_RECIP_DEVICE)
        return 0;

    switch (type) {
    case 0x01:
        *data = usbd_slave_device;
        *len = sizeof usbd_slave_device;
        return 1;
    case 0x02:
        *data = usbd_slave_config;
        *len = sizeof usbd_slave_config;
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
            *data = usbd_str_product_slave;
            *len = sizeof usbd_str_product_slave;
            return 1;
        case KM_USB_STR_IDX_SERIAL:
            *data = g_serial_desc;
            *len = sizeof g_serial_desc;
            return 1;
        default:
            return 0;
        }
    default:
        return 0;                  /* BOS (15) and others: STALL */
    }
}

/* Data stage of SET_REPORT received. */
static int on_set_report_data(const uint8_t *data, uint16_t len)
{
    if (s_set_report_iface == 0u && s_set_report_type == HID_RT_OUTPUT) {
        s_pc_leds = data[0];       /* no report ID on the keyboard */
    } else if (s_set_report_iface == 2u && s_set_report_type == HID_RT_FEATURE &&
               len >= 4u) {
        if (data[0] == KM_HID_CMD_BOOTLOADER_B0 &&
            data[1] == KM_HID_CMD_BOOTLOADER_B1 &&
            data[2] == KM_HID_CMD_BOOTLOADER_B2 &&
            data[3] == KM_HID_CMD_BOOTLOADER_B3)
            schedule_boot(ms_now());
        else if (data[0] == KM_HID_CMD_BACK_TO_PCA_B0 &&
                 data[1] == KM_HID_CMD_BACK_TO_PCA_B1 &&
                 data[2] == KM_HID_CMD_BACK_TO_PCA_B2 &&
                 data[3] == KM_HID_CMD_BACK_TO_PCA_B3)
            start_back_to_pc_a(ms_now());
    }
    return 1;                      /* anything else: accepted, ignored */
}

static int get_report(unsigned intf_no, uint8_t type, uint8_t id)
{
    unsigned i;

    if (intf_no == 0u) {
        for (i = 0; i < HIDQ_KBD_LEN; i++)
            s_ctl_buf[i] = s_sent_kbd[i];
        usb_ctl_reply(s_ctl_buf, HIDQ_KBD_LEN);
        return 1;
    }
    if (intf_no == 1u) {
        uint16_t n = (s_protocol[1] == HID_PROTOCOL_BOOT) ?
                     HIDQ_MOUSE_BOOT_LEN : HIDQ_MOUSE_REPORT_LEN;
        for (i = 0; i < n; i++)
            s_ctl_buf[i] = 0u;
        usb_ctl_reply(s_ctl_buf, n);
        return 1;
    }
    if (type == HID_RT_FEATURE && id == KM_HID_REPORT_ID_VENDOR) {
        s_ctl_buf[0] = KM_HID_REPORT_ID_VENDOR;
        km_put_le16(&s_ctl_buf[1], KM_FW_VERSION);
        s_ctl_buf[3] = own_status_flags();
        s_ctl_buf[4] = s_pc_leds;
        s_ctl_buf[5] = (s_master_link && s_selected) ? 1u : 0u;
        s_ctl_buf[6] = 0u;
        s_ctl_buf[7] = 0u;
        usb_ctl_reply(s_ctl_buf, KM_HID_VENDOR_FEATURE_LEN);
        return 1;
    }
    if (type == HID_RT_INPUT && id == KM_HID_REPORT_ID_CONSUMER) {
        s_ctl_buf[0] = KM_HID_REPORT_ID_CONSUMER;
        km_put_le16(&s_ctl_buf[1], s_sent_consumer);
        usb_ctl_reply(s_ctl_buf, 3u);
        return 1;
    }
    return 0;
}

static int s_class_request(const struct usb_setup *s)
{
    unsigned intf_no = s->wIndex & 0xFFu;

    if (intf_no >= HID_IFACES)
        return 0;

    switch (s->bRequest) {
    case HID_GET_REPORT:
        return get_report(intf_no, (uint8_t)(s->wValue >> 8),
                          (uint8_t)(s->wValue & 0xFFu));
    case HID_GET_IDLE:
        s_ctl_buf[0] = s_idle[intf_no];
        usb_ctl_reply(s_ctl_buf, 1u);
        return 1;
    case HID_GET_PROTOCOL:
        s_ctl_buf[0] = s_protocol[intf_no];
        usb_ctl_reply(s_ctl_buf, 1u);
        return 1;
    case HID_SET_IDLE:
        s_idle[intf_no] = (uint8_t)(s->wValue >> 8);
        usb_ctl_ack();
        return 1;
    case HID_SET_PROTOCOL:
        s_protocol[intf_no] = (uint8_t)(s->wValue & 1u);
        usb_ctl_ack();
        return 1;
    case HID_SET_REPORT:
        if (s->wLength == 0u || s->wLength > KM_USB_EP0_SIZE)
            return 0;
        s_set_report_iface = (uint8_t)intf_no;
        s_set_report_type = (uint8_t)(s->wValue >> 8);
        usb_ctl_receive(s_ctl_buf, s->wLength, on_set_report_data);
        return 1;
    default:
        return 0;
    }
}

static void s_endpoint_event(unsigned ep, uint32_t ep_reg)
{
    if ((ep_reg & USB_EPR_CTR_TX) != 0u) {
        usb_ep_clear_ctr_tx(ep);
        if (ep < 4u)
            s_busy[ep] = 0u;
    }
    if ((ep_reg & USB_EPR_CTR_RX) != 0u)
        usb_ep_clear_ctr_rx(ep);
}

static void s_bus_events(uint32_t isr_snap)
{
    /* A suspend after the last SOF/wake-up keeps the flag set; a wake-up
     * or SOF (without a later suspend) clears it. */
    if ((isr_snap & USB_ISTR_SUSP) != 0u && (isr_snap & USB_ISTR_WKUP) == 0u)
        s_suspended = 1u;
    else if ((isr_snap & (USB_ISTR_WKUP | USB_ISTR_SOF)) != 0u)
        s_suspended = 0u;
}

static const struct usb_role s_slave_usb = {
    s_bus_reset,
    s_set_configuration,
    s_clear_halt,
    s_get_descriptor,
    s_class_request,
    0,                      /* vendor requests: STALL */
    s_endpoint_event,
    s_bus_events,
};

/* Send one report on an interrupt IN endpoint if configured and idle. */
static int hid_send(unsigned ep, const uint8_t *data, unsigned n)
{
    if (usb_configuration() == 0u || s_busy[ep])
        return 0;
    s_busy[ep] = 1u;
    usb_ep_transmit(ep, s_ep_pma[ep], data, n);
    return 1;
}

static void drain_queues(void)
{
    const uint8_t *kb_reports = hidq_kbd_peek(&s_q);
    uint8_t buf[HIDQ_MOUSE_REPORT_LEN];
    unsigned n;
    uint16_t usage;

    if (kb_reports != 0 && hid_send(EP_KBD, kb_reports, HIDQ_KBD_LEN)) {
        for (n = 0; n < HIDQ_KBD_LEN; n++)
            s_sent_kbd[n] = kb_reports[n];
        hidq_kbd_pop(&s_q);
    }

    {
        int boot = (s_protocol[1] == HID_PROTOCOL_BOOT);
        n = hidq_mouse_build(&s_q, boot, buf);
        if (n != 0u && hid_send(EP_MOUSE, buf, n))
            hidq_mouse_sent(&s_q, boot);
    }

    if (hidq_consumer_peek(&s_q, &usage)) {
        buf[0] = KM_HID_REPORT_ID_CONSUMER;
        km_put_le16(&buf[1], usage);
        if (hid_send(EP_MISC, buf, 3u)) {
            s_sent_consumer = usage;
            hidq_consumer_pop(&s_q);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Frames from the MASTER                                              */
/* ------------------------------------------------------------------ */
static int32_t le16s(const uint8_t *p)
{
    return (int32_t)(int16_t)km_get_le16(p);
}

static void master_frame(unsigned ch, const struct km_parser *f)
{
    uint32_t now = ms_now();
    const uint8_t *p = f->payload;

    (void)ch;
    if (f->type >= KM_T_UPSTREAM_MIN)
        return;                    /* not even link activity */

    s_last_rx = now;
    s_master_link = 1u;

    switch (f->type) {
    case KM_T_KBD_REPORT:
        if (f->len >= KM_LEN_KBD_REPORT) {
            hidq_push_kbd(&s_q, p);
            s_traffic_seen = 1u;
            s_traffic_time = now;
        }
        break;
    case KM_T_MOUSE_REPORT:
        if (f->len >= KM_LEN_MOUSE_REPORT) {
            hidq_push_mouse(&s_q, p[KM_MOUSE_OFF_BUTTONS],
                            le16s(&p[KM_MOUSE_OFF_DX]), le16s(&p[KM_MOUSE_OFF_DY]),
                            (int8_t)p[KM_MOUSE_OFF_WHEEL], (int8_t)p[KM_MOUSE_OFF_PAN]);
            s_traffic_seen = 1u;
            s_traffic_time = now;
        }
        break;
    case KM_T_CONSUMER_REPORT:
        if (f->len >= KM_LEN_CONSUMER_REPORT)
            hidq_push_consumer(&s_q, km_get_le16(p));
        break;
    case KM_T_ALL_UP:
        hidq_all_up(&s_q);
        break;
    case KM_T_SLAVE_TO_BOOT:
        schedule_boot(now);
        break;
    case KM_T_LINK_BEAT:
        if (f->len >= KM_LEN_LINK_BEAT)
            s_selected = (uint8_t)(p[0] & KM_LINK_BEAT_IS_TARGET);
        break;
    default:
        break;                     /* link activity only */
    }
}

/* ------------------------------------------------------------------ */
/* 1 ms tasks and main loop                                            */
/* ------------------------------------------------------------------ */
static void tasks_1ms(uint32_t now)
{
    board_double_tap_task(now);

    /* Link watchdog */
    if (s_master_link && (uint32_t)(now - s_last_rx) >= KM_LINK_SILENCE_MS) {
        s_master_link = 0u;
        s_selected = 0u;
        hidq_all_up(&s_q);
    }

    /* Back-to-PC-A repeat, aligned to absolute 50 ms boundaries */
    if (s_back_pending) {
        if (!s_master_link || !s_selected ||
            (int32_t)(now - s_back_deadline) >= 0)
            s_back_pending = 0u;
        else if ((now % KM_BACK_TO_PCA_REPEAT_MS) == 0u)
            (void)link_send(LINK_CH, KM_T_BACK_TO_PC_A, 0, 0u);
    }

    /* Status report while linked, probe while not */
    if ((uint32_t)(now - s_last_status) >=
        (s_master_link ? KM_SLAVE_REPORT_PERIOD_MS : KM_SLAVE_PROBE_PERIOD_MS)) {
        uint8_t srep[KM_SLAVE_REPORT_SIZE];
        s_last_status = now;
        serport_gate(LINK_CH, 1);
        km_slave_report_build(srep, own_status_flags(), s_pc_leds, KM_FW_VERSION);
        (void)link_send(LINK_CH, KM_T_SLAVE_REPORT, srep, KM_SLAVE_REPORT_SIZE);
    }

    /* Release the line again after a probe while the link is down */
    if (!s_master_link && serport_gated(LINK_CH) && serport_drained(LINK_CH))
        serport_gate(LINK_CH, 0);

    /* Bootloader entry (no ALL_UP first) */
    if (s_boot_pending &&
        (uint32_t)(now - s_boot_time) >= KM_BOOT_ENTRY_DELAY_MS)
        board_enter_bootloader();

    /* LED */
    if (!s_master_link)
        led_set(((now / KM_LED_SLOW_HALF_MS) & 1u) != 0u);
    else
        led_set(s_traffic_seen &&
                (uint32_t)(now - s_traffic_time) < KM_TRAFFIC_LED_MS);
}

void slave_run(void)
{
    uint32_t last_tick;

    hidq_init(&s_q);
    km_parser_init(&s_parser);
    serport_open(LINK_CH);            /* TX gated off */

    sn_load();
    usb_init(&s_slave_usb);

    last_tick = ms_now();
    for (;;) {
        uint32_t now;

        usb_poll();
        link_drain(LINK_CH, &s_parser, master_frame);
        drain_queues();

        now = ms_now();
        if (now != last_tick) {
            last_tick = now;
            tasks_1ms(now);
        }
    }
}
