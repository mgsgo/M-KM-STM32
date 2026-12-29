/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * clock.c - PLL bring-up and SysTick time base.
 *
 * Same sequence and register values as the bootloader:
 *   FLASH_ACR = 0x12; HSE on, wait up to 100000 polls;
 *   HSE ok : RCC_CFGR = 0x001D8400 (PLL = 9 times HSE, 72 MHz; USB clock
 *            PLL/1.5; APB1 divided by 2)
 *   no HSE : HSE off, RCC_CFGR = 0x00688400 (PLL = 12 times half the HSI,
 *            48 MHz; USB clock undivided)
 *   PLL on, wait ready, switch SW to PLL, wait SWS = PLL.
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "board_pins.h"
#include "clock.h"
#include "irq_handlers.h"

volatile uint32_t g_ms_now;

static uint32_t s_sysclk_hz = 8000000ul;   /* HSI after reset */

void clk_setup_pll(void)
{
    uint32_t polls;

    /* Defensive: if something left the PLL running as SYSCLK, step back to
     * HSI before reprogramming it. After a reset this is never the case. */
    if ((RCC->CFGR & RCC_CFGR_SWS_Msk) != 0u) {
        RCC->CFGR &= ~RCC_CFGR_SW_Msk;
        while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != 0u) {
        }
    }
    RCC->CR &= ~RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) != 0u) {
    }

    FLASH->ACR = KM_FLASH_ACR_VALUE;

    RCC->CR |= RCC_CR_HSEON;
    for (polls = 0; polls < KM_HSE_STARTUP_POLLS; polls++) {
        if ((RCC->CR & RCC_CR_HSERDY) != 0u)
            break;
    }

    if ((RCC->CR & RCC_CR_HSERDY) != 0u) {
        RCC->CFGR = KM_RCC_CFGR_HSE_PLL;
        s_sysclk_hz = KM_SYSCLK_HSE_HZ;
    } else {
        RCC->CR &= ~RCC_CR_HSEON;
        RCC->CFGR = KM_RCC_CFGR_HSI_PLL;
        s_sysclk_hz = KM_SYSCLK_HSI_HZ;
    }

    RCC->CR |= RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {
    }
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW_Msk) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != RCC_CFGR_SWS_PLL) {
    }
}

uint32_t clock_sysclk_hz(void)
{
    return s_sysclk_hz;
}

uint32_t clock_pclk2_hz(void)
{
    return s_sysclk_hz;
}

uint32_t clock_pclk1_hz(void)
{
    return s_sysclk_hz / 2u;
}

void systick_init(void)
{
    SysTick->LOAD = KM_SYSTICK_1MS_RELOAD(s_sysclk_hz);
    SysTick->VAL = 0u;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE | SysTick_CTRL_TICKINT |
                    SysTick_CTRL_ENABLE;   /* = 7 */
}

void SysTick_Handler(void)
{
    g_ms_now++;
}

void clk_wait_ms(uint32_t n)
{
    uint32_t start = ms_now();
    /* "<=": the first tick edge may come at once, so wait one more edge to
     * guarantee at least n full milliseconds. */
    while ((uint32_t)(ms_now() - start) <= n) {
    }
}
