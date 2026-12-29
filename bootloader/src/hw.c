/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * hw.c - clock tree, SysTick tick, GPIO for LED and USB D+, system reset.
 */
#include "hw.h"
#include "mcu_regs.h"
#include "board_pins.h"
#include "flash_layout.h"

/* Replace the 4-bit CNF:MODE field of pin `pin` (8..15) in a CRH register. */
static void gpio_set_mode_hi(volatile uint32_t *crh, unsigned pin, uint32_t nibble)
{
    unsigned sh = GPIO_CR_SHIFT(pin);
    *crh = (*crh & ~(0xFul << sh)) | (nibble << sh);
}

uint32_t hw_clock_init(void)
{
    uint32_t polls = KM_HSE_STARTUP_POLLS;
    uint32_t hz;

    FLASH->ACR = KM_FLASH_ACR_VALUE;

    RCC->CR |= RCC_CR_HSEON;
    while ((RCC->CR & RCC_CR_HSERDY) == 0u && polls != 0u)
        polls--;

    if ((RCC->CR & RCC_CR_HSERDY) != 0u) {
        RCC->CFGR = KM_RCC_CFGR_HSE_PLL;
        hz = KM_SYSCLK_HSE_HZ;
    } else {
        RCC->CR &= ~RCC_CR_HSEON;
        RCC->CFGR = KM_RCC_CFGR_HSI_PLL;
        hz = KM_SYSCLK_HSI_HZ;
    }

    RCC->CR |= RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {
    }
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW_Msk) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != RCC_CFGR_SWS_PLL) {
    }
    return hz;
}

void hw_tick_init(uint32_t core_hz)
{
    SysTick->LOAD = KM_SYSTICK_1MS_RELOAD(core_hz);
    SysTick->VAL = 0u;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE | SysTick_CTRL_ENABLE;   /* 5 */
}

int hw_tick_elapsed(void)
{
    return (SysTick->CTRL & SysTick_CTRL_COUNTFLAG) != 0u;
}

void hw_gpio_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPCEN;
    GPIOC->BSRR = 1ul << KM_PIN_LED;                  /* high = LED off */
    gpio_set_mode_hi(&GPIOC->CRH, KM_PIN_LED, KM_GPIO_CFG_OUT_PP_2MHZ);
}

void hw_led_toggle(void)
{
    GPIOC->ODR ^= 1ul << KM_PIN_LED;
}

void hw_usb_dp_pulse(void)
{
    unsigned ms = 0u;

    GPIOA->BRR = 1ul << KM_PIN_USB_DP;
    gpio_set_mode_hi(&GPIOA->CRH, KM_PIN_USB_DP, KM_GPIO_CFG_OUT_PP_2MHZ);
    (void)hw_tick_elapsed();                          /* start on a fresh tick */
    while (ms < KM_USB_DP_PULSE_BOOT_MS) {
        if (hw_tick_elapsed())
            ms++;
    }
    gpio_set_mode_hi(&GPIOA->CRH, KM_PIN_USB_DP, KM_GPIO_CFG_IN_FLOAT);
}

void hw_system_reset(void)
{
    __asm__ volatile ("dsb" ::: "memory");
    SCB->AIRCR = KM_AIRCR_SYSRESET;
    __asm__ volatile ("dsb" ::: "memory");
    for (;;) {
    }
}
