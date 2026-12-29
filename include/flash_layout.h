/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * flash_layout.h - flash map, device-ID page record, application validity
 * rule and backup-register handshake values.
 *
 * Source: docs/spec/02-flash-map-and-boot-handshake.md.
 * Freestanding C99; only <stdint.h> is needed.
 *
 *   0x08000000 .. 0x08001BFF  bootloader (pages 0..6, 7 KB, SWD only)
 *   0x08001C00 .. 0x08001FFF  device-ID page (page 7, written once by BL)
 *   0x08002000 .. flash end   application (vector table at 0x08002000)
 */
#ifndef KM_FLASH_LAYOUT_H
#define KM_FLASH_LAYOUT_H

#include <stdint.h>

/* ---- Map --------------------------------------------------------------- */
#define KM_FLASH_BASE          0x08000000ul
#define KM_FLASH_PAGE_SIZE     1024ul        /* constant for the whole used range */

#define KM_BOOT_BASE           0x08000000ul
#define KM_BOOT_SIZE           0x1C00ul      /* 7 KB */
#define KM_IDPAGE_ADDR         0x08001C00ul
#define KM_APP_BASE            0x08002000ul
#define KM_APP_VECTOR_ADDR     KM_APP_BASE
#define KM_APP_LINK_END        0x08010000ul  /* app link region: 56 KB */
#define KM_APP_LINK_SIZE       (KM_APP_LINK_END - KM_APP_BASE)

/* Flash-size register (16 bit, KB). 0 or > 512 => assume 64 KB. */
#define KM_FLASH_SIZE_REG_ADDR 0x1FFFF7E0ul
#define KM_FLASH_SIZE_KB_MAX   512u
#define KM_FLASH_SIZE_KB_DEFAULT 64u

/* Conservative cap for the DFU-writable area (see docs/spec/_gaps.md):
 * never program/read beyond 0x08010000 even if a clone part reports
 * 128 KB. km_flash_end_from_kb() gives the register-based end; callers that
 * want the cap use km_app_area_end(). */
#define KM_APP_AREA_CAP        0x08010000ul

/* RAM: 20 KB, initial stack pointer at the top. */
#define KM_RAM_BASE            0x20000000ul
#define KM_RAM_SIZE            0x5000ul
#define KM_RAM_TOP             (KM_RAM_BASE + KM_RAM_SIZE)   /* 0x20005000 */

/* Register-based flash end from the 16-bit flash-size value (in KB). */
static inline uint32_t km_flash_end_from_kb(uint16_t size_kb)
{
    uint32_t kb = size_kb;
    if (kb == 0u || kb > KM_FLASH_SIZE_KB_MAX)
        kb = KM_FLASH_SIZE_KB_DEFAULT;
    return (uint32_t)KM_FLASH_BASE + kb * 1024u;
}

/* End (exclusive) of the area DFU may program/read: register-based end,
 * capped at KM_APP_AREA_CAP. */
static inline uint32_t km_app_area_end(uint16_t size_kb)
{
    uint32_t end = km_flash_end_from_kb(size_kb);
    return (end > (uint32_t)KM_APP_AREA_CAP) ? (uint32_t)KM_APP_AREA_CAP : end;
}

/* ---- Application validity (spec 02 section 4) -------------------------- */
#define KM_APP_SP_MIN_EXCL     0x20000000ul  /* SP must be >  this */
#define KM_APP_SP_MAX_INCL     0x20010000ul  /* SP must be <= this */
#define KM_APP_PC_MIN          (KM_APP_BASE + 8u) /* 0x08002008 */

/* sp/pc = first two words at KM_APP_BASE; flash_end = exclusive end. */
static inline int km_app_is_valid(uint32_t sp, uint32_t pc, uint32_t flash_end)
{
    uint32_t pc_addr = pc & ~1u;
    if (sp <= (uint32_t)KM_APP_SP_MIN_EXCL || sp > (uint32_t)KM_APP_SP_MAX_INCL)
        return 0;
    if ((sp & 3u) != 0u)
        return 0;
    if ((pc & 1u) == 0u)
        return 0;
    if (pc_addr < (uint32_t)KM_APP_PC_MIN || pc_addr >= flash_end)
        return 0;
    return 1;
}

/* ---- Device-ID page record (20 bytes, little-endian words) ------------- */
#define KM_IDREC_OFF_MAGIC     0u
#define KM_IDREC_OFF_W0        4u
#define KM_IDREC_OFF_W1        8u
#define KM_IDREC_OFF_W2        12u
#define KM_IDREC_OFF_CHECK     16u
#define KM_IDREC_SIZE          20u
#define KM_IDREC_WORDS         5u
#define KM_IDREC_MAGIC         0x4E53314Bul  /* bytes 4B 31 53 4E */

/* check = ~(magic ^ w0 ^ w1 ^ w2) */
static inline uint32_t km_idrec_check(uint32_t w0, uint32_t w1, uint32_t w2)
{
    return ~((uint32_t)KM_IDREC_MAGIC ^ w0 ^ w1 ^ w2);
}

/* rec[0..4] = magic, w0, w1, w2, check */
static inline int km_idrec_is_valid(const uint32_t rec[KM_IDREC_WORDS])
{
    return rec[0] == (uint32_t)KM_IDREC_MAGIC &&
           rec[4] == km_idrec_check(rec[1], rec[2], rec[3]);
}

/* ---- Hardware unique ID (96 bit) --------------------------------------- */
#define KM_UID_ADDR_W0         0x1FFFF7E8ul
#define KM_UID_ADDR_W1         0x1FFFF7ECul
#define KM_UID_ADDR_W2         0x1FFFF7F0ul

/* Valid if not all zero and not all ones (clone parts read all zeros). */
static inline int km_uid_is_valid(uint32_t w0, uint32_t w1, uint32_t w2)
{
    return (w0 | w1 | w2) != 0u && (w0 & w1 & w2) != 0xFFFFFFFFul;
}

/* Value XORed into W0 when a generated ID is not a valid UID. */
#define KM_IDGEN_FIXUP_XOR     0xA5A5A5A5ul

/* ---- Backup-register handshake (low 16 bits of BKP_DRx) --------------- */
#define KM_BKP_ENTRY_REQUEST   0x424Cu   /* BKP_DR1: app asks for bootloader */
#define KM_BKP_BOOT_PENDING    0xB007u   /* BKP_DR2: double-tap window open */

/* Double-tap window: application clears BKP_DR2 at this uptime. */
#define KM_DOUBLE_TAP_CLOSE_MS 500u

/* SCB_AIRCR value that requests a system reset. */
#define KM_AIRCR_SYSRESET      0x05FA0004ul

#endif /* KM_FLASH_LAYOUT_H */
