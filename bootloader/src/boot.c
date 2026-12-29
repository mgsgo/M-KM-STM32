/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * boot.c - boot decision and hand-over to the application.
 *
 * Entry reasons (any one keeps the bootloader in DFU mode):
 *   - BKP_DR1 holds the entry-request marker (software entry);
 *   - BKP_DR2 holds the boot-pending marker and the reset was not a
 *     power-on/power-down reset (RESET double-tap, early application reset);
 *   - PB13 is held low;
 *   - the application image is not valid.
 * No clock is changed here.
 */
#include <stdint.h>
#include "boot.h"
#include "flash.h"
#include "flash_layout.h"
#include "board_pins.h"
#include "mcu_regs.h"

#define BKP_PWR_CLOCKS (RCC_APB1ENR_PWREN | RCC_APB1ENR_BKPEN)

static int sample_button_low(void)
{
    unsigned sh = GPIO_CR_SHIFT(KM_PIN_BOOTBTN);
    int low;

    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    GPIOB->ODR |= 1ul << KM_PIN_BOOTBTN;                       /* pull-up */
    GPIOB->CRH = (GPIOB->CRH & ~(0xFul << sh)) |
                 ((uint32_t)KM_GPIO_CFG_IN_PULL << sh);
    for (volatile unsigned i = 0u; i < KM_BOOTBTN_SETTLE_LOOPS; i++) {
    }
    low = (GPIOB->IDR & (1ul << KM_PIN_BOOTBTN)) == 0u;

    GPIOB->CRH = (GPIOB->CRH & ~(0xFul << sh)) |
                 ((uint32_t)KM_GPIO_CFG_IN_FLOAT << sh);
    GPIOB->ODR &= ~(1ul << KM_PIN_BOOTBTN);
    RCC->APB2ENR &= ~RCC_APB2ENR_IOPBEN;
    return low;
}

int boot_dfu_requested(void)
{
    int request = 0;
    uint32_t dr1, dr2;

    RCC->APB1ENR |= BKP_PWR_CLOCKS;
    dr1 = BKP->DR1 & 0xFFFFu;
    dr2 = BKP->DR2 & 0xFFFFu;

    if (dr1 == KM_BKP_ENTRY_REQUEST)
        request = 1;
    if (dr2 == KM_BKP_BOOT_PENDING && (RCC->CSR & RCC_CSR_PORRSTF) == 0u)
        request = 1;

    RCC->CSR |= RCC_CSR_RMVF;                 /* the application sees no flags */

    if (dr1 != 0u || dr2 != 0u) {
        PWR->CR |= PWR_CR_DBP;
        BKP->DR1 = 0u;
        BKP->DR2 = 0u;
        PWR->CR &= ~PWR_CR_DBP;
    }
    RCC->APB1ENR &= ~BKP_PWR_CLOCKS;

    if (sample_button_low())
        request = 1;
    return request;
}

int boot_app_valid(void)
{
    const volatile uint32_t *vec = (const volatile uint32_t *)KM_APP_VECTOR_ADDR;

    return km_app_is_valid(vec[0], vec[1], fl_app_end());
}

void boot_start_app(void)
{
    const volatile uint32_t *vec = (const volatile uint32_t *)KM_APP_VECTOR_ADDR;
    uint32_t sp = vec[0];
    uint32_t pc = vec[1];

    RCC->APB1ENR |= BKP_PWR_CLOCKS;
    PWR->CR |= PWR_CR_DBP;
    BKP->DR2 = KM_BKP_BOOT_PENDING;           /* open the double-tap window */
    PWR->CR &= ~PWR_CR_DBP;
    RCC->APB1ENR &= ~BKP_PWR_CLOCKS;

    SCB->VTOR = KM_APP_VECTOR_ADDR;
    __asm__ volatile (
        "msr msp, %0\n\t"
        "bx  %1\n\t"
        : : "r" (sp), "r" (pc) : "memory");
    __builtin_unreachable();
}
