/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * flash.c - register-level flash driver (RM0008 / PM0075 sequences).
 *
 * The CPU executes from flash while it is being written; the flash
 * interface stalls instruction fetches until each operation ends, so no
 * RAM-resident code is needed.
 */
#include "flash.h"
#include "mcu_regs.h"
#include "flash_layout.h"

#define FL_SR_FLAGS (FLASH_SR_EOP | FLASH_SR_PGERR | FLASH_SR_WRPRTERR)

uint32_t fl_app_end(void)
{
    return km_app_area_end(FSIZE_KB);
}

void fl_unlock(void)
{
    if ((FLASH->CR & FLASH_CR_LOCK) != 0u) {
        FLASH->KEYR = FLASH_KEY1;
        FLASH->KEYR = FLASH_KEY2;
    }
}

void fl_lock(void)
{
    FLASH->CR |= FLASH_CR_LOCK;
}

static void fl_wait_idle(void)
{
    while ((FLASH->SR & FLASH_SR_BSY) != 0u) {
    }
}

/* Clear the status flags (write 1 to clear) and report a write error. */
static int fl_take_error(void)
{
    uint32_t sr = FLASH->SR & FL_SR_FLAGS;

    FLASH->SR = sr;
    return (sr & (FLASH_SR_PGERR | FLASH_SR_WRPRTERR)) != 0u;
}

fl_result_t fl_erase_page(uint32_t page_addr)
{
    int bad;

    fl_wait_idle();
    FLASH->CR |= FLASH_CR_PER;
    FLASH->AR = page_addr;
    FLASH->CR |= FLASH_CR_STRT;
    __asm__ volatile ("nop");          /* BSY rises one cycle after STRT */
    fl_wait_idle();
    bad = fl_take_error();
    FLASH->CR &= ~FLASH_CR_PER;
    return bad ? FL_ERR_PROG : FL_OK;
}

fl_result_t fl_program(uint32_t addr, const uint8_t *src, uint32_t len)
{
    while (len != 0u) {
        volatile uint16_t *cell = (volatile uint16_t *)addr;
        uint16_t hw = src[0];
        int bad;

        if (len >= 2u) {
            hw |= (uint16_t)((uint16_t)src[1] << 8);
            len -= 2u;
        } else {
            hw |= 0xFF00u;
            len = 0u;
        }
        src += 2;
        addr += 2u;

        if (hw == 0xFFFFu)
            continue;                  /* erased state already */

        FLASH->CR |= FLASH_CR_PG;
        *cell = hw;
        fl_wait_idle();
        bad = fl_take_error();
        if (!bad && *cell != hw) {
            FLASH->CR &= ~FLASH_CR_PG;
            return FL_ERR_VERIFY;
        }
        FLASH->CR &= ~FLASH_CR_PG;
        if (bad)
            return FL_ERR_PROG;
    }
    return FL_OK;
}
