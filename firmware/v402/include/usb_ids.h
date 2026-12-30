/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * usb_ids.h - USB identity of the three device personalities
 * (bootloader, MASTER application, SLAVE application).
 *
 * Source: docs/spec/01-usb-ids-and-strings.md. Every value here is an
 * externally visible interface fact (hosts, scripts and the OS match on it),
 * so changes must be coordinated with the host programs.
 *
 * IMPORTANT: the PIDs 0x0001..0x0003 under VID 0x1209 come from the test
 * range of pid.codes. Use them for private or lab work only; hardware that
 * is handed out needs PIDs allocated for it. Every
 * host-side match (Windows host, Linux host, udev rule, tools) must change at
 * the same time.
 *
 * Strings are given as plain ASCII C literals; the USB stacks convert them to
 * UTF-16LE string descriptors (length = 2 + 2 * chars, no terminator).
 */
#ifndef KM_USB_IDS_H
#define KM_USB_IDS_H

/* ---- Vendor / product ------------------------------------------------- */
#define KM_USB_VID            0x1209u  /* pid.codes */
#define KM_USB_PID_BOOTLOADER 0x0001u  /* pid.codes test PID */
#define KM_USB_PID_MASTER     0x0002u  /* pid.codes test PID */
#define KM_USB_PID_SLAVE      0x0003u  /* pid.codes test PID */

/* bcdDevice is the same for all three. Change it whenever an MS OS 2.0
 * descriptor set changes (Windows caches per VID/PID/bcdDevice). */
#define KM_USB_BCD_DEVICE     0x0100u   /* bootloader, SLAVE */
#define KM_USB_BCD_DEVICE_MASTER 0x0120u /* MASTER: composite (KM + XVC), interface names (4.02) */

/* bcdUSB: 0x0201 advertises BOS support (bootloader, MASTER). */
#define KM_USB_BCD_USB_BOOTLOADER 0x0201u
#define KM_USB_BCD_USB_MASTER     0x0201u
#define KM_USB_BCD_USB_SLAVE      0x0200u

#define KM_USB_EP0_SIZE       64u

/* Configuration descriptor values (same for all three). */
#define KM_USB_CONFIG_VALUE   1u
#define KM_USB_CONFIG_ATTR    0x80u   /* bus powered */
#define KM_USB_CONFIG_POWER   50u     /* x 2 mA = 100 mA */

/* ---- String indices --------------------------------------------------- */
#define KM_USB_STR_IDX_LANGID       0u
#define KM_USB_STR_IDX_MANUFACTURER 1u
#define KM_USB_STR_IDX_PRODUCT      2u
#define KM_USB_STR_IDX_SERIAL       3u
#define KM_USB_STR_IDX_DFU_IF       4u   /* bootloader only */
#define KM_USB_STR_IDX_MASTER_IF_KM  4u  /* MASTER interface 0 name (the bootloader is another image) */
#define KM_USB_STR_IDX_MASTER_IF_XVC 5u  /* MASTER interface 1 name */

#define KM_USB_LANGID_EN_US   0x0409u

/* ---- String texts (verbatim, spec 00 section 5) ----------------------- */
#define KM_USB_STR_MANUFACTURER      "USB-KM Project"
#define KM_USB_STR_PRODUCT_BOOTLOADER "USB-KM Bootloader"
#define KM_USB_STR_PRODUCT_MASTER    "USB-KM Master"
#define KM_USB_STR_PRODUCT_SLAVE     "USB-KM Slave"
#define KM_USB_STR_DFU_INTERFACE     "Application Flash"

/* Longest string text each personality must be able to return. */
#define KM_USB_STR_MAX_CHARS_BOOTLOADER 39u
#define KM_USB_STR_MAX_CHARS_APP        31u

/* Serial text: "%08X%08X%08X" of the three ID words, always 24 chars of
 * 0-9A-F. All-zero serial is used by an application without any valid ID. */
#define KM_USB_SERIAL_CHARS   24u
#define KM_USB_SERIAL_ZERO    "000000000000000000000000"

/* ---- WinUSB / MS OS 2.0 ----------------------------------------------- */
/* DeviceInterfaceGUID registry text, braces included, upper case. */
#define KM_USB_GUID_BOOTLOADER "{6E1A4D3B-8F2C-4A57-9B11-3D5C7E9A0F24}"
#define KM_USB_GUID_MASTER     "{8A3F2C61-5B7E-4D19-A2C4-6E0F9B13D7A5}"
#define KM_USB_GUID_CHARS      38u

/* Vendor request that returns the MS OS 2.0 descriptor set. */
#define KM_USB_MSOS20_VENDOR_CODE   0x20u
#define KM_USB_MSOS20_REQTYPE       0xC0u  /* device-to-host, vendor, device */
#define KM_USB_MSOS20_DESC_INDEX    0x0007u /* wIndex MS_OS_20_DESCRIPTOR_INDEX */
#define KM_USB_MSOS20_SET_LEN       162u   /* bootloader */
#define KM_USB_MSOS20_SET_LEN_MASTER 338u  /* two function subsets */
#define KM_USB_MSOS20_WINVER        0x06030000ul /* Windows 8.1 */
#define KM_USB_BOS_LEN              33u

/* Platform-capability UUID that marks the MS OS 2.0 entry in the BOS (value
 * in spec 01 section 5), stored here in descriptor byte order: the first
 * three UUID fields little-endian, the rest as written. Usable as an
 * initialiser: static const uint8_t x[16] = KM_USB_MSOS20_PLATFORM_UUID; */
#define KM_USB_MSOS20_PLATFORM_UUID \
    { 0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C, \
      0x9C, 0xD2, 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F }

/* ---- MASTER vendor interface endpoints -------------------------------- */
#define KM_USB_MASTER_EP_OUT  0x01u   /* bulk OUT 64, host -> MASTER */
#define KM_USB_MASTER_EP_IN   0x82u   /* bulk IN 64,  MASTER -> host */
#define KM_USB_MASTER_EP_SIZE 64u

/* MASTER interface 1: XVC JTAG adapter (endpoints in firmware/src/xvc.h). */
#define KM_USB_GUID_XVC       "{BD5F2C11-885E-4401-9CC7-0EC261709F84}"

/* ---- SLAVE HID endpoints ---------------------------------------------- */
#define KM_USB_SLAVE_EP_KBD      0x81u /* interface 0, boot keyboard */
#define KM_USB_SLAVE_EP_MOUSE    0x82u /* interface 1, boot mouse */
#define KM_USB_SLAVE_EP_MISC     0x83u /* interface 2, consumer + vendor feature */
#define KM_USB_SLAVE_EP_SIZE     8u
#define KM_USB_SLAVE_EP_INTERVAL 1u
#define KM_USB_HID_BCD           0x0111u

/* HID report IDs on interface 2 */
#define KM_HID_REPORT_ID_CONSUMER 1u
#define KM_HID_REPORT_ID_VENDOR   2u
#define KM_HID_VENDOR_FEATURE_LEN 8u   /* including report ID */

/* Vendor feature commands (SET_REPORT feature, interface 2), first 4 bytes */
#define KM_HID_CMD_BOOTLOADER_B0 0x02u
#define KM_HID_CMD_BOOTLOADER_B1 0xB1u
#define KM_HID_CMD_BOOTLOADER_B2 0x42u /* 'B' */
#define KM_HID_CMD_BOOTLOADER_B3 0x4Cu /* 'L' */
#define KM_HID_CMD_BACK_TO_PCA_B0 0x02u
#define KM_HID_CMD_BACK_TO_PCA_B1 0xC1u
#define KM_HID_CMD_BACK_TO_PCA_B2 0x50u /* 'P' */
#define KM_HID_CMD_BACK_TO_PCA_B3 0x41u /* 'A' */

/* ---- DFU (bootloader) -------------------------------------------------- */
#define KM_DFU_TRANSFER_SIZE   1024u
#define KM_DFU_ATTRIBUTES      0x0Fu   /* CanDnload|CanUpload|ManifTolerant|WillDetach */
#define KM_DFU_DETACH_TIMEOUT  255u
#define KM_DFU_BCD_VERSION     0x0110u
#define KM_DFU_POLL_TIMEOUT_MS 5u

#endif /* KM_USB_IDS_H */
