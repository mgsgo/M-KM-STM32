/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * usb_desc.c - all constant descriptors of the application.
 *
 * Field values come from include/usb_ids.h; the resulting bytes must equal
 * the golden tables in docs/spec/07 (checked by scripts/check_descriptors.py).
 * The MS OS 2.0 set is a constant table (162 bytes) instead of being built
 * at run time.
 */
#include <stdint.h>

#include "usb_ids.h"
#include "usb_desc.h"
#include "xvc.h"

#define LO(v) ((uint8_t)((v) & 0xFFu))
#define HI(v) ((uint8_t)(((v) >> 8) & 0xFFu))
#define B0(v) ((uint8_t)((v) & 0xFFu))
#define B1(v) ((uint8_t)(((v) >> 8) & 0xFFu))
#define B2(v) ((uint8_t)(((v) >> 16) & 0xFFu))
#define B3(v) ((uint8_t)(((v) >> 24) & 0xFFu))

/* One UTF-16LE code unit for an ASCII character. */
#define U(c) (uint8_t)(c), 0x00u

/* Descriptor type codes (USB 2.0 table 9-5, HID 1.11, BOS). */
#define DT_DEVICE     0x01u
#define DT_CONFIG     0x02u
#define DT_STRING     0x03u
#define DT_INTERFACE  0x04u
#define DT_ENDPOINT   0x05u
#define DT_BOS        0x0Fu
#define DT_DEVCAP     0x10u
#define DT_HID        0x21u
#define DT_REPORT     0x22u

#define EP_BULK       0x02u
#define EP_INTERRUPT  0x03u

/* ------------------------------------------------------------------ */
/* MASTER: vendor interface for WinUSB                                */
/* ------------------------------------------------------------------ */
const uint8_t usbd_master_device[DESC_DEVICE_LEN] = {
    18, DT_DEVICE,
    LO(KM_USB_BCD_USB_MASTER), HI(KM_USB_BCD_USB_MASTER),
    0x00, 0x00, 0x00,                       /* class/subclass/protocol */
    KM_USB_EP0_SIZE,
    LO(KM_USB_VID), HI(KM_USB_VID),
    LO(KM_USB_PID_MASTER), HI(KM_USB_PID_MASTER),
    LO(KM_USB_BCD_DEVICE_MASTER), HI(KM_USB_BCD_DEVICE_MASTER),
    KM_USB_STR_IDX_MANUFACTURER, KM_USB_STR_IDX_PRODUCT, KM_USB_STR_IDX_SERIAL,
    1                                       /* configurations */
};

const uint8_t usbd_master_config[DESC_MASTER_CONFIG_LEN] = {
    /* configuration */
    9, DT_CONFIG, LO(DESC_MASTER_CONFIG_LEN), HI(DESC_MASTER_CONFIG_LEN),
    2, KM_USB_CONFIG_VALUE, 0, KM_USB_CONFIG_ATTR, KM_USB_CONFIG_POWER,
    /* interface 0: vendor class, 2 endpoints */
    9, DT_INTERFACE, 0, 0, 2, 0xFF, 0x00, 0x00, KM_USB_STR_IDX_MASTER_IF_KM,
    /* EP 0x01 bulk OUT 64 */
    7, DT_ENDPOINT, KM_USB_MASTER_EP_OUT, EP_BULK,
    LO(KM_USB_MASTER_EP_SIZE), HI(KM_USB_MASTER_EP_SIZE), 0,
    /* EP 0x82 bulk IN 64 */
    7, DT_ENDPOINT, KM_USB_MASTER_EP_IN, EP_BULK,
    LO(KM_USB_MASTER_EP_SIZE), HI(KM_USB_MASTER_EP_SIZE), 0,
    /* interface 1: XVC, vendor class, 2 endpoints */
    9, DT_INTERFACE, XVC_ITF_NUM, 0, 2, 0xFF, 0x00, 0x00, KM_USB_STR_IDX_MASTER_IF_XVC,
    7, DT_ENDPOINT, XVC_EP_OUT, EP_BULK, XVC_EP_SIZE, 0, 0,
    7, DT_ENDPOINT, 0x80u | XVC_EP_IN, EP_BULK, XVC_EP_SIZE, 0, 0,
};

/* BOS: a single platform-capability entry that points Windows to the
 * MS OS 2.0 descriptor set (same bytes as in the bootloader). */
const uint8_t usbd_master_bos[DESC_BOS_LEN] = {
    5, DT_BOS, LO(DESC_BOS_LEN), HI(DESC_BOS_LEN), 1,
    28, DT_DEVCAP, 0x05, 0x00,              /* platform capability */
    0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C,
    0x9C, 0xD2, 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F,
    B0(KM_USB_MSOS20_WINVER), B1(KM_USB_MSOS20_WINVER),
    B2(KM_USB_MSOS20_WINVER), B3(KM_USB_MSOS20_WINVER),
    LO(KM_USB_MSOS20_SET_LEN_MASTER), HI(KM_USB_MSOS20_SET_LEN_MASTER),
    KM_USB_MSOS20_VENDOR_CODE,
    0x00                                    /* bAltEnumCode */
};

/* MS OS 2.0 descriptor set of the composite device: set header, one
 * configuration subset, and per interface a function subset with compatible ID
 * WINUSB and its own DeviceInterfaceGUIDs (KM master, XVC). */
#define MSOS_FUNC_LEN   (8u + 20u + 132u)
#define MSOS_CFG_LEN    (8u + 2u * MSOS_FUNC_LEN)
_Static_assert(10u + MSOS_CFG_LEN == DESC_MSOS20_LEN, "MS OS 2.0 size");

const uint8_t usbd_master_msos20[DESC_MSOS20_LEN] = {
    /* set header */
    10, 0, 0x00, 0x00,
    B0(KM_USB_MSOS20_WINVER), B1(KM_USB_MSOS20_WINVER),
    B2(KM_USB_MSOS20_WINVER), B3(KM_USB_MSOS20_WINVER),
    LO(DESC_MSOS20_LEN), HI(DESC_MSOS20_LEN),
    /* configuration subset */
    8, 0, 0x01, 0x00, 0, 0, LO(MSOS_CFG_LEN), HI(MSOS_CFG_LEN),
    /* function subset, interface 0 */
    8, 0, 0x02, 0x00, 0, 0, LO(MSOS_FUNC_LEN), HI(MSOS_FUNC_LEN),
    /* compatible ID */
    20, 0, 0x03, 0x00,
    'W', 'I', 'N', 'U', 'S', 'B', 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    /* registry property DeviceInterfaceGUIDs, REG_MULTI_SZ */
    132, 0, 0x04, 0x00,
    0x07, 0x00,
    42, 0,
    U('D'), U('e'), U('v'), U('i'), U('c'), U('e'), U('I'), U('n'),
    U('t'), U('e'), U('r'), U('f'), U('a'), U('c'), U('e'), U('G'),
    U('U'), U('I'), U('D'), U('s'), U('\0'),
    80, 0,
    /* {8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5} */
    U('{'), U('8'), U('A'), U('3'), U('F'), U('2'), U('C'), U('6'),
    U('1'), U('-'), U('5'), U('B'), U('7'), U('E'), U('-'), U('4'),
    U('D'), U('1'), U('9'), U('-'), U('A'), U('2'), U('C'), U('4'),
    U('-'), U('6'), U('E'), U('0'), U('F'), U('9'), U('B'), U('1'),
    U('3'), U('D'), U('7'), U('A'), U('5'), U('}'),
    U('\0'), U('\0'),
    /* function subset, interface 1 */
    8, 0, 0x02, 0x00, 1, 0, LO(MSOS_FUNC_LEN), HI(MSOS_FUNC_LEN),
    /* compatible ID */
    20, 0, 0x03, 0x00,
    'W', 'I', 'N', 'U', 'S', 'B', 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    /* registry property DeviceInterfaceGUIDs, REG_MULTI_SZ */
    132, 0, 0x04, 0x00,
    0x07, 0x00,
    42, 0,
    U('D'), U('e'), U('v'), U('i'), U('c'), U('e'), U('I'), U('n'),
    U('t'), U('e'), U('r'), U('f'), U('a'), U('c'), U('e'), U('G'),
    U('U'), U('I'), U('D'), U('s'), U('\0'),
    80, 0,
    /* {BD5F2C11-885E-4401-9CC7-0EC261709F84} */
    U('{'), U('B'), U('D'), U('5'), U('F'), U('2'), U('C'), U('1'),
    U('1'), U('-'), U('8'), U('8'), U('5'), U('E'), U('-'), U('4'),
    U('4'), U('0'), U('1'), U('-'), U('9'), U('C'), U('C'), U('7'),
    U('-'), U('0'), U('E'), U('C'), U('2'), U('6'), U('1'), U('7'),
    U('0'), U('9'), U('F'), U('8'), U('4'), U('}'),
    U('\0'), U('\0'),
};

/* ------------------------------------------------------------------ */
/* SLAVE: HID composite (keyboard, mouse, consumer + vendor feature)   */
/* ------------------------------------------------------------------ */
const uint8_t usbd_slave_device[DESC_DEVICE_LEN] = {
    18, DT_DEVICE,
    LO(KM_USB_BCD_USB_SLAVE), HI(KM_USB_BCD_USB_SLAVE),
    0x00, 0x00, 0x00,
    KM_USB_EP0_SIZE,
    LO(KM_USB_VID), HI(KM_USB_VID),
    LO(KM_USB_PID_SLAVE), HI(KM_USB_PID_SLAVE),
    LO(KM_USB_BCD_DEVICE), HI(KM_USB_BCD_DEVICE),
    KM_USB_STR_IDX_MANUFACTURER, KM_USB_STR_IDX_PRODUCT, KM_USB_STR_IDX_SERIAL,
    1
};

#define HID_CLASS_DESC(report_len) \
    9, DT_HID, LO(KM_USB_HID_BCD), HI(KM_USB_HID_BCD), 0x00, 1, \
    DT_REPORT, LO(report_len), HI(report_len)

#define HID_IN_EP(addr) \
    7, DT_ENDPOINT, (addr), EP_INTERRUPT, \
    LO(KM_USB_SLAVE_EP_SIZE), HI(KM_USB_SLAVE_EP_SIZE), KM_USB_SLAVE_EP_INTERVAL

const uint8_t usbd_slave_config[DESC_SLAVE_CONFIG_LEN] = {
    9, DT_CONFIG, LO(DESC_SLAVE_CONFIG_LEN), HI(DESC_SLAVE_CONFIG_LEN),
    3, KM_USB_CONFIG_VALUE, 0, KM_USB_CONFIG_ATTR, KM_USB_CONFIG_POWER,
    /* interface 0: boot keyboard */
    9, DT_INTERFACE, 0, 0, 1, 0x03, 0x01, 0x01, 0,
    HID_CLASS_DESC(DESC_HID_KBD_LEN),
    HID_IN_EP(KM_USB_SLAVE_EP_KBD),
    /* interface 1: boot mouse */
    9, DT_INTERFACE, 1, 0, 1, 0x03, 0x01, 0x02, 0,
    HID_CLASS_DESC(DESC_HID_MOUSE_LEN),
    HID_IN_EP(KM_USB_SLAVE_EP_MOUSE),
    /* interface 2: consumer control + vendor feature */
    9, DT_INTERFACE, 2, 0, 1, 0x03, 0x00, 0x00, 0,
    HID_CLASS_DESC(DESC_HID_MISC_LEN),
    HID_IN_EP(KM_USB_SLAVE_EP_MISC),
};

/* Keyboard: 8 modifier bits, reserved byte, 5 LED outputs + pad, six
 * key slots with usages 0..255 (LANG1/LANG2 included). */
const uint8_t usbd_hid_report_kbd[DESC_HID_KBD_LEN] = {
    0x05, 0x01,             /* Usage Page (Generic Desktop) */
    0x09, 0x06,             /* Usage (Keyboard) */
    0xA1, 0x01,             /* Collection (Application) */
    0x05, 0x07,             /*   Usage Page (Keyboard/Keypad) */
    0x19, 0xE0,             /*   Usage Minimum (LeftControl) */
    0x29, 0xE7,             /*   Usage Maximum (Right GUI) */
    0x15, 0x00,             /*   Logical Minimum (0) */
    0x25, 0x01,             /*   Logical Maximum (1) */
    0x75, 0x01,             /*   Report Size (1) */
    0x95, 0x08,             /*   Report Count (8) */
    0x81, 0x02,             /*   Input (Data, Var, Abs) */
    0x95, 0x01,             /*   Report Count (1) */
    0x75, 0x08,             /*   Report Size (8) */
    0x81, 0x01,             /*   Input (Const) */
    0x95, 0x05,             /*   Report Count (5) */
    0x75, 0x01,             /*   Report Size (1) */
    0x05, 0x08,             /*   Usage Page (LEDs) */
    0x19, 0x01,             /*   Usage Minimum (Num Lock) */
    0x29, 0x05,             /*   Usage Maximum (Kana) */
    0x91, 0x02,             /*   Output (Data, Var, Abs) */
    0x95, 0x01,             /*   Report Count (1) */
    0x75, 0x03,             /*   Report Size (3) */
    0x91, 0x01,             /*   Output (Const) */
    0x95, 0x06,             /*   Report Count (6) */
    0x75, 0x08,             /*   Report Size (8) */
    0x15, 0x00,             /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00,       /*   Logical Maximum (255) */
    0x05, 0x07,             /*   Usage Page (Keyboard/Keypad) */
    0x19, 0x00,             /*   Usage Minimum (0) */
    0x2A, 0xFF, 0x00,       /*   Usage Maximum (255) */
    0x81, 0x00,             /*   Input (Data, Array) */
    0xC0                    /* End Collection */
};

/* Mouse: 5 buttons, X/Y 16-bit relative, wheel and AC Pan 8-bit relative. */
const uint8_t usbd_hid_report_mouse[DESC_HID_MOUSE_LEN] = {
    0x05, 0x01,             /* Usage Page (Generic Desktop) */
    0x09, 0x02,             /* Usage (Mouse) */
    0xA1, 0x01,             /* Collection (Application) */
    0x09, 0x01,             /*   Usage (Pointer) */
    0xA1, 0x00,             /*   Collection (Physical) */
    0x05, 0x09,             /*     Usage Page (Button) */
    0x19, 0x01,             /*     Usage Minimum (1) */
    0x29, 0x05,             /*     Usage Maximum (5) */
    0x15, 0x00,             /*     Logical Minimum (0) */
    0x25, 0x01,             /*     Logical Maximum (1) */
    0x95, 0x05,             /*     Report Count (5) */
    0x75, 0x01,             /*     Report Size (1) */
    0x81, 0x02,             /*     Input (Data, Var, Abs) */
    0x95, 0x01,             /*     Report Count (1) */
    0x75, 0x03,             /*     Report Size (3) */
    0x81, 0x01,             /*     Input (Const) */
    0x05, 0x01,             /*     Usage Page (Generic Desktop) */
    0x09, 0x30,             /*     Usage (X) */
    0x09, 0x31,             /*     Usage (Y) */
    0x16, 0x01, 0x80,       /*     Logical Minimum (-32767) */
    0x26, 0xFF, 0x7F,       /*     Logical Maximum (32767) */
    0x75, 0x10,             /*     Report Size (16) */
    0x95, 0x02,             /*     Report Count (2) */
    0x81, 0x06,             /*     Input (Data, Var, Rel) */
    0x09, 0x38,             /*     Usage (Wheel) */
    0x15, 0x81,             /*     Logical Minimum (-127) */
    0x25, 0x7F,             /*     Logical Maximum (127) */
    0x75, 0x08,             /*     Report Size (8) */
    0x95, 0x01,             /*     Report Count (1) */
    0x81, 0x06,             /*     Input (Data, Var, Rel) */
    0x05, 0x0C,             /*     Usage Page (Consumer) */
    0x0A, 0x38, 0x02,       /*     Usage (AC Pan) */
    0x15, 0x81,             /*     Logical Minimum (-127) */
    0x25, 0x7F,             /*     Logical Maximum (127) */
    0x75, 0x08,             /*     Report Size (8) */
    0x95, 0x01,             /*     Report Count (1) */
    0x81, 0x06,             /*     Input (Data, Var, Rel) */
    0xC0,                   /*   End Collection */
    0xC0                    /* End Collection */
};

/* Interface 2: Consumer Control (report ID 1) and vendor page 0xFF00
 * usage 1 with an 8-byte feature report (report ID 2). */
const uint8_t usbd_hid_report_misc[DESC_HID_MISC_LEN] = {
    0x05, 0x0C,             /* Usage Page (Consumer) */
    0x09, 0x01,             /* Usage (Consumer Control) */
    0xA1, 0x01,             /* Collection (Application) */
    0x85, 0x01,             /*   Report ID (1) */
    0x15, 0x00,             /*   Logical Minimum (0) */
    0x26, 0xFF, 0x03,       /*   Logical Maximum (0x3FF) */
    0x19, 0x00,             /*   Usage Minimum (0) */
    0x2A, 0xFF, 0x03,       /*   Usage Maximum (0x3FF) */
    0x75, 0x10,             /*   Report Size (16) */
    0x95, 0x01,             /*   Report Count (1) */
    0x81, 0x00,             /*   Input (Data, Array) */
    0xC0,                   /* End Collection */
    0x06, 0x00, 0xFF,       /* Usage Page (Vendor 0xFF00) */
    0x09, 0x01,             /* Usage (1) */
    0xA1, 0x01,             /* Collection (Application) */
    0x85, 0x02,             /*   Report ID (2) */
    0x15, 0x00,             /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00,       /*   Logical Maximum (255) */
    0x75, 0x08,             /*   Report Size (8) */
    0x95, 0x07,             /*   Report Count (7) */
    0x09, 0x01,             /*   Usage (1) */
    0xB1, 0x02,             /*   Feature (Data, Var, Abs) */
    0xC0                    /* End Collection */
};

/* ------------------------------------------------------------------ */
/* Fixed strings (serial number is built at run time, serial_no.c)     */
/* ------------------------------------------------------------------ */
const uint8_t usbd_str_langid[4] = {
    4, DT_STRING, LO(KM_USB_LANGID_EN_US), HI(KM_USB_LANGID_EN_US)
};

/* "USB-KM Project" */
const uint8_t usbd_str_manufacturer[30] = {
    30, DT_STRING,
    U('U'), U('S'), U('B'), U('-'), U('K'), U('M'), U(' '),
    U('P'), U('r'), U('o'), U('j'), U('e'), U('c'), U('t')
};

/* "USB-KM Master" */
const uint8_t usbd_str_product_master[28] = {
    28, DT_STRING,
    U('U'), U('S'), U('B'), U('-'), U('K'), U('M'), U(' '),
    U('M'), U('a'), U('s'), U('t'), U('e'), U('r')
};

/* "USB-KM Master (KM link)": name of interface 0 (Windows shows it for that function) */
const uint8_t usbd_str_master_if_km[48] = {
    48, DT_STRING,
    U('U'), U('S'), U('B'), U('-'), U('K'), U('M'), U(' '),
    U('M'), U('a'), U('s'), U('t'), U('e'), U('r'), U(' '),
    U('('), U('K'), U('M'), U(' '), U('l'), U('i'), U('n'),
    U('k'), U(')')
};

/* "USB-KM Master (XVC JTAG)": name of interface 1 */
const uint8_t usbd_str_master_if_xvc[50] = {
    50, DT_STRING,
    U('U'), U('S'), U('B'), U('-'), U('K'), U('M'), U(' '),
    U('M'), U('a'), U('s'), U('t'), U('e'), U('r'), U(' '),
    U('('), U('X'), U('V'), U('C'), U(' '), U('J'), U('T'),
    U('A'), U('G'), U(')')
};

/* "USB-KM Slave" */
const uint8_t usbd_str_product_slave[26] = {
    26, DT_STRING,
    U('U'), U('S'), U('B'), U('-'), U('K'), U('M'), U(' '),
    U('S'), U('l'), U('a'), U('v'), U('e')
};
