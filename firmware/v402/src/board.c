/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * board.c - pins and the application side of the bootloader handshake
 * (docs/spec/02 section 6, docs/spec/05 section 1).
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "board_pins.h"
#include "flash_layout.h"
#include "clock.h"
#include "board.h"

void gpio_config(GPIO_TypeDef *port, unsigned pin, unsigned nibble)
{
    volatile uint32_t *cr = (pin < 8u) ? &port->CRL : &port->CRH;
    unsigned shift = GPIO_CR_SHIFT(pin);
    *cr = (*cr & ~(0xFul << shift)) | ((uint32_t)(nibble & 0xFu) << shift);
}

void gpio_input_pullup(GPIO_TypeDef *port, unsigned pin)
{
    port->BSRR = 1ul << pin;               /* ODR bit = 1 selects pull-up */
    gpio_config(port, pin, KM_GPIO_CFG_IN_PULL);
}

void board_gpio_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN |
                    RCC_APB2ENR_IOPCEN;
    GPIOC->BSRR = 1ul << KM_PIN_LED;       /* high = LED off */
    gpio_config(GPIOC, KM_PIN_LED, KM_GPIO_CFG_OUT_PP_2MHZ);
}

void led_set(int lit)
{
    if (lit)
        GPIOC->BRR = 1ul << KM_PIN_LED;
    else
        GPIOC->BSRR = 1ul << KM_PIN_LED;
}

/* Wait for the next edge of the millisecond counter. */
static void wait_next_ms(void)
{
    uint32_t t = ms_now();
    while (ms_now() == t) {
    }
}

int board_role_is_master(void)
{
    unsigned i;
    unsigned low = 0u;

    gpio_input_pullup(GPIOB, KM_PIN_ROLE);
    clk_wait_ms(KM_ROLE_SETTLE_MS);
    for (i = 0; i < KM_ROLE_SAMPLES; i++) {
        if (i != 0u)
            wait_next_ms();
        if ((GPIOB->IDR & (1ul << KM_PIN_ROLE)) == 0u)
            low++;
    }
    return low >= KM_ROLE_MASTER_MIN_LOW;
}

void board_usb_dp_pulse(void)
{
    GPIOA->BRR = 1ul << KM_PIN_USB_DP;     /* output level low first */
    gpio_config(GPIOA, KM_PIN_USB_DP, KM_GPIO_CFG_OUT_PP_2MHZ);
    clk_wait_ms(KM_USB_DP_PULSE_APP_MS);
    gpio_config(GPIOA, KM_PIN_USB_DP, KM_GPIO_CFG_IN_FLOAT);
}

/* Enable PWR/BKP clocks and open write access to the backup domain. */
static void bkp_unlock(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_PWREN | RCC_APB1ENR_BKPEN;
    PWR->CR |= PWR_CR_DBP;
}

void board_double_tap_task(uint32_t now)
{
    static uint8_t closed;

    if (closed || now < KM_DOUBLE_TAP_CLOSE_MS)
        return;
    closed = 1u;
    bkp_unlock();
    BKP->DR2 = 0u;
    PWR->CR &= ~PWR_CR_DBP;
}

void board_enter_bootloader(void)
{
    bkp_unlock();
    BKP->DR1 = KM_BKP_ENTRY_REQUEST;
    __asm__ volatile ("dsb" ::: "memory");
    SCB->AIRCR = KM_AIRCR_SYSRESET;
    for (;;) {
    }
}
