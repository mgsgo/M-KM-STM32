/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * usb_desc.h - constant USB descriptors of the MASTER and SLAVE
 * personalities (golden bytes: docs/spec/07). scripts/check_descriptors.py
 * finds these arrays by symbol name in the ELF and compares them byte for
 * byte with the spec, so keep the names stable.
 */
#ifndef APP_USB_DESC_H
#define APP_USB_DESC_H

#include <stdint.h>

#define DESC_DEVICE_LEN        18u
#define DESC_MASTER_CONFIG_LEN 55u
#define DESC_SLAVE_CONFIG_LEN  84u
#define DESC_BOS_LEN           33u
#define DESC_MSOS20_LEN        338u
#define DESC_HID_KBD_LEN       65u
#define DESC_HID_MOUSE_LEN     79u
#define DESC_HID_MISC_LEN      48u
#define DESC_HID_CLASS_LEN     9u

/* Offset of the HID class descriptor of SLAVE interface i in the
 * configuration set: 18 + 25 * i. */
#define DESC_SLAVE_HID_OFFSET(i) (18u + 25u * (unsigned)(i))

extern const uint8_t usbd_master_device[DESC_DEVICE_LEN];
extern const uint8_t usbd_master_config[DESC_MASTER_CONFIG_LEN];
extern const uint8_t usbd_master_bos[DESC_BOS_LEN];
extern const uint8_t usbd_master_msos20[DESC_MSOS20_LEN];

extern const uint8_t usbd_slave_device[DESC_DEVICE_LEN];
extern const uint8_t usbd_slave_config[DESC_SLAVE_CONFIG_LEN];
extern const uint8_t usbd_hid_report_kbd[DESC_HID_KBD_LEN];
extern const uint8_t usbd_hid_report_mouse[DESC_HID_MOUSE_LEN];
extern const uint8_t usbd_hid_report_misc[DESC_HID_MISC_LEN];

extern const uint8_t usbd_str_langid[4];
extern const uint8_t usbd_str_manufacturer[30];
extern const uint8_t usbd_str_product_master[28];
extern const uint8_t usbd_str_product_slave[26];
extern const uint8_t usbd_str_master_if_km[48];
extern const uint8_t usbd_str_master_if_xvc[50];

#endif /* APP_USB_DESC_H */
