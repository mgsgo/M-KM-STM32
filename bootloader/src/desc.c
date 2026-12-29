/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * desc.c - constant USB descriptor tables for the bootloader.
 *
 * Strings are written as C11 UTF-16 literals (u"..."), so the compiler emits
 * the UTF-16LE code units directly; nothing is converted at run time except
 * the serial number. Multi-byte fields rely on the little-endian byte order
 * of the Cortex-M3, which is also the USB wire order.
 */
#include "desc.h"
#include "usb_ids.h"

/* Little-endian split of a 16-bit descriptor field. */
#define BYTE0(v) ((uint8_t)(v))
#define BYTE1(v) ((uint8_t)((unsigned long)(v) >> 8))

#define DT_DEVICE        1u
#define DT_CONFIG        2u
#define DT_STRING        3u
#define DT_INTERFACE     4u
#define DT_BOS           15u
#define DT_DEVCAP        16u
#define DT_DFU_FUNCTION  0x21u

#define CFG_TOTAL_LEN    27u

__attribute__((used))
const uint8_t bl_desc_device[18] = {
    18, DT_DEVICE,
    BYTE0(KM_USB_BCD_USB_BOOTLOADER), BYTE1(KM_USB_BCD_USB_BOOTLOADER),
    0x00, 0x00, 0x00,                       /* class from interface */
    KM_USB_EP0_SIZE,
    BYTE0(KM_USB_VID), BYTE1(KM_USB_VID),
    BYTE0(KM_USB_PID_BOOTLOADER), BYTE1(KM_USB_PID_BOOTLOADER),
    BYTE0(KM_USB_BCD_DEVICE), BYTE1(KM_USB_BCD_DEVICE),
    KM_USB_STR_IDX_MANUFACTURER, KM_USB_STR_IDX_PRODUCT, KM_USB_STR_IDX_SERIAL,
    1                                       /* bNumConfigurations */
};

__attribute__((used))
const uint8_t bl_desc_config[CFG_TOTAL_LEN] = {
    /* configuration */
    9, DT_CONFIG, BYTE0(CFG_TOTAL_LEN), BYTE1(CFG_TOTAL_LEN),
    1,                                      /* bNumInterfaces */
    KM_USB_CONFIG_VALUE, 0, KM_USB_CONFIG_ATTR, KM_USB_CONFIG_POWER,
    /* interface 0, alternate 0: DFU mode, no endpoints */
    9, DT_INTERFACE, 0, 0, 0, 0xFE, 0x01, 0x02, KM_USB_STR_IDX_DFU_IF,
    /* DFU functional descriptor */
    9, DT_DFU_FUNCTION, KM_DFU_ATTRIBUTES,
    BYTE0(KM_DFU_DETACH_TIMEOUT), BYTE1(KM_DFU_DETACH_TIMEOUT),
    BYTE0(KM_DFU_TRANSFER_SIZE), BYTE1(KM_DFU_TRANSFER_SIZE),
    BYTE0(KM_DFU_BCD_VERSION), BYTE1(KM_DFU_BCD_VERSION)
};

/* BOS with one platform capability: MS OS 2.0 descriptor-set information. */
struct bos_layout {
    uint8_t  head5[5];
    uint8_t  cap_head[4];
    uint8_t  uuid[16];
    uint32_t win_version;
    uint16_t set_length;
    uint8_t  vendor_code;
    uint8_t  alt_enum_code;
} __attribute__((packed));

__attribute__((used))
const struct bos_layout bl_desc_bos = {
    { 5, DT_BOS, BYTE0(KM_USB_BOS_LEN), BYTE1(KM_USB_BOS_LEN), 1 },
    { 28, DT_DEVCAP, 0x05 /* platform */, 0 },
    KM_USB_MSOS20_PLATFORM_UUID,
    KM_USB_MSOS20_WINVER,
    KM_USB_MSOS20_SET_LEN,
    KM_USB_MSOS20_VENDOR_CODE,
    0
};
_Static_assert(sizeof(struct bos_layout) == KM_USB_BOS_LEN, "BOS size");

/* MS OS 2.0 descriptor set for the whole device: set header, WINUSB
 * compatible-ID feature, then one registry value named DeviceInterfaceGUIDs
 * of type REG_MULTI_SZ. */
struct msos20_layout {
    /* set header */
    uint16_t hdr_len;
    uint16_t hdr_type;
    uint32_t hdr_win_version;
    uint16_t hdr_total;
    /* compatible ID */
    uint16_t cid_len;
    uint16_t cid_type;
    uint8_t  cid_id[8];
    uint8_t  cid_sub_id[8];
    /* registry property */
    uint16_t reg_len;
    uint16_t reg_type;
    uint16_t reg_data_type;
    uint16_t reg_name_len;
    uint16_t reg_name[21];
    uint16_t reg_data_len;
    uint16_t reg_data[40];
} __attribute__((packed));

__attribute__((used))
const struct msos20_layout bl_desc_msos20 = {
    10, 0x0000, KM_USB_MSOS20_WINVER, KM_USB_MSOS20_SET_LEN,
    20, 0x0003, "WINUSB", { 0 },
    132, 0x0004, 7 /* REG_MULTI_SZ */, 42,
    u"DeviceInterfaceGUIDs",
    80,
    u"" KM_USB_GUID_BOOTLOADER              /* + NUL, + second NUL (padding) */
};
_Static_assert(sizeof(struct msos20_layout) == KM_USB_MSOS20_SET_LEN, "MS OS 2.0 size");
_Static_assert(sizeof(u"" KM_USB_GUID_BOOTLOADER) / 2u == KM_USB_GUID_CHARS + 1u, "GUID length");

/* String descriptor holding the literal `text` without terminator. Dropping
 * the NUL of the initialiser is intended (C11 6.7.9p14); GCC 15 and later
 * warn about it under -Wextra, so that one diagnostic is silenced here. */
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 15
#pragma GCC diagnostic ignored "-Wunterminated-string-initialization"
#endif
#define STRING_DESC(name, text)                                              \
    __attribute__((used)) const struct {                                     \
        uint8_t  len;                                                        \
        uint8_t  type;                                                       \
        uint16_t text16[sizeof(u"" text) / 2u - 1u];                         \
    } __attribute__((packed)) name = { sizeof(u"" text), DT_STRING, u"" text }

__attribute__((used))
const uint8_t bl_desc_str0[4] = {
    4, DT_STRING, BYTE0(KM_USB_LANGID_EN_US), BYTE1(KM_USB_LANGID_EN_US)
};
STRING_DESC(bl_desc_str1, KM_USB_STR_MANUFACTURER);
STRING_DESC(bl_desc_str2, KM_USB_STR_PRODUCT_BOOTLOADER);
STRING_DESC(bl_desc_str4, KM_USB_STR_DFU_INTERFACE);

/* String 3 lives in RAM; it is filled once before USB starts. */
static struct {
    uint8_t  len;
    uint8_t  type;
    uint16_t text16[KM_USB_SERIAL_CHARS];
} __attribute__((packed)) serial_desc;

void desc_set_serial(const uint32_t words[3])
{
    static const char hex[] = "0123456789ABCDEF";
    unsigned pos = 0u;

    for (unsigned w = 0u; w < 3u; w++) {
        for (int shift = 28; shift >= 0; shift -= 4)
            serial_desc.text16[pos++] = (uint16_t)hex[(words[w] >> shift) & 0xFu];
    }
    serial_desc.len = (uint8_t)sizeof(serial_desc);
    serial_desc.type = DT_STRING;
}

/* Entries 0..4 are string indices 0..4; then device, configuration, BOS. */
#define REF(obj) { &(obj), sizeof(obj) }
static const desc_ref_t desc_table[8] = {
    REF(bl_desc_str0), REF(bl_desc_str1), REF(bl_desc_str2),
    REF(serial_desc), REF(bl_desc_str4),
    REF(bl_desc_device), REF(bl_desc_config), REF(bl_desc_bos)
};

int desc_lookup(uint8_t type, uint8_t index, desc_ref_t *out)
{
    unsigned slot;

    if (type == DT_STRING) {
        if (index > KM_USB_STR_IDX_DFU_IF)
            return 0;
        slot = index;
    } else if (type == DT_DEVICE) {
        slot = 5u;
    } else if (type == DT_CONFIG) {
        slot = 6u;
    } else if (type == DT_BOS) {
        slot = 7u;
    } else {
        return 0;                            /* incl. device qualifier (6) */
    }
    *out = desc_table[slot];
    return 1;
}

desc_ref_t desc_msos20_set(void)
{
    desc_ref_t r = { &bl_desc_msos20, sizeof(bl_desc_msos20) };
    return r;
}
