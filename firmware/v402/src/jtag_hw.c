/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* XVC (JTAG) function. Origin: written for this project and its companion
 * STM32F103 JTAG adapter project; no third-party code. See THIRD_PARTY.md. */
/*
 * jtag_hw.c - JTAG pins, DWT cycle counter, SPI1 + DMA1 (Ch2 RX, Ch3 TX).
 * jhw_spi() is polled: it returns after the transfer, no interrupt is used.
 *
 * Pins: TCK PA5, TDI PA7, TMS PA4 (push-pull 50 MHz while enabled), TDO PA6
 * (input with pull-up while enabled). Released: all of them and PB0 floating.
 * PB1 may share a net with PA6 (wire on revision A01): always a floating input.
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "board.h"
#include "jtag_hal.h"

#define CFG_IN_FLOAT  0x4u
#define CFG_IN_PULL   0x8u
#define CFG_OUT_50M   0x3u
#define CFG_AF_50M    0xBu

#define RX_CH  DMA1->CH[1]      /* channel 2 = SPI1_RX */
#define TX_CH  DMA1->CH[2]      /* channel 3 = SPI1_TX */

static void spi_dma_reset(void)
{
    RX_CH.CCR = 0u;
    TX_CH.CCR = 0u;
    DMA1->IFCR = DMA_IFCR_ALL(2) | DMA_IFCR_ALL(3);
    RCC->APB2RSTR |= RCC_APB2RSTR_SPI1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_SPI1RST;
}

int jhw_init(void)
{
    uint32_t a, b;
    volatile int i;

    gpio_config(GPIOB, 1u, CFG_IN_FLOAT);
    COREDEBUG_DEMCR |= COREDEBUG_DEMCR_TRCENA;
    DWT->CYCCNT = 0u;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA;
    a = DWT->CYCCNT;
    for (i = 0; i < 16; i++) {
    }
    b = DWT->CYCCNT;
    return b != a;              /* 0: no cycle counter (some clones) */
}

void jhw_enable(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN | RCC_APB2ENR_SPI1EN;
    RCC->AHBENR |= RCC_AHBENR_DMA1EN;
    gpio_config(GPIOB, 1u, CFG_IN_FLOAT);
    gpio_config(GPIOB, 0u, CFG_IN_FLOAT);
    spi_dma_reset();

    /* Levels first, then directions: no glitch. PA6: ODR = 1 selects pull-up. */
    GPIOA->BSRR = PIN_TMS | PIN_TDO | ((PIN_TCK | PIN_TDI) << 16);
    gpio_config(GPIOA, 6u, CFG_IN_PULL);
    gpio_config(GPIOA, 5u, CFG_OUT_50M);
    gpio_config(GPIOA, 7u, CFG_OUT_50M);
    gpio_config(GPIOA, 4u, CFG_OUT_50M);
}

void jhw_release(void)
{
    unsigned pin;

    for (pin = 4u; pin <= 7u; pin++)
        gpio_config(GPIOA, pin, CFG_IN_FLOAT);
    gpio_config(GPIOB, 0u, CFG_IN_FLOAT);
    spi_dma_reset();            /* clocks stay on */
}

/* GPIO -> SPI: TCK is idle as GPIO; configure CR1 (CPOL = idle), enable, then
 * switch PA5/PA7 to alternate function. SPI -> GPIO: wait for DMA, TXE and
 * not busy, put the levels into ODR, then switch back. out == in is allowed. */
void jhw_spi(const jspi_t *c, const uint8_t *out, uint8_t *in, uint32_t n)
{
    uint32_t cr1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI |
                   ((uint32_t)c->br << SPI_CR1_BR_Pos) |
                   (c->cpol ? SPI_CR1_CPOL : 0u) | (c->cpha ? SPI_CR1_CPHA : 0u) |
                   (c->lsb ? SPI_CR1_LSBFIRST : 0u);
    uint32_t set = 0u, clr = 0u;

    if (n == 0u)
        return;
    SPI1->CR1 = cr1;
    SPI1->CR1 = cr1 | SPI_CR1_SPE;
    gpio_config(GPIOA, 5u, CFG_AF_50M);
    gpio_config(GPIOA, 7u, CFG_AF_50M);

    (void)SPI1->DR;             /* drop a stale RXNE */
    (void)SPI1->SR;
    DMA1->IFCR = DMA_IFCR_ALL(2) | DMA_IFCR_ALL(3);

    RX_CH.CCR = 0u;
    RX_CH.CPAR = (uint32_t)(uintptr_t)&SPI1->DR;
    RX_CH.CMAR = (uint32_t)(uintptr_t)in;
    RX_CH.CNDTR = n;
    RX_CH.CCR = DMA_CCR_PL_HIGH | DMA_CCR_MINC;

    TX_CH.CCR = 0u;
    TX_CH.CPAR = (uint32_t)(uintptr_t)&SPI1->DR;
    TX_CH.CMAR = (uint32_t)(uintptr_t)out;
    TX_CH.CNDTR = n;
    TX_CH.CCR = DMA_CCR_PL_HIGH | DMA_CCR_DIR | DMA_CCR_MINC;

    /* RX first, then TX (RM0008 25.3.9) */
    SPI1->CR2 = SPI_CR2_RXDMAEN;
    RX_CH.CCR |= DMA_CCR_EN;
    TX_CH.CCR |= DMA_CCR_EN;
    SPI1->CR2 = SPI_CR2_RXDMAEN | SPI_CR2_TXDMAEN;

    while ((DMA1->ISR & (DMA_ISR_TCIF(2) | DMA_ISR_TEIF(2) | DMA_ISR_TEIF(3))) == 0u) {
    }
    while ((SPI1->SR & SPI_SR_TXE) == 0u) {
    }
    while ((SPI1->SR & SPI_SR_BSY) != 0u) {
    }

    if (c->cpol) set |= PIN_TCK; else clr |= PIN_TCK;
    if (c->last_tdi) set |= PIN_TDI; else clr |= PIN_TDI;
    GPIOA->BSRR = set | (clr << 16);
    gpio_config(GPIOA, 5u, CFG_OUT_50M);
    gpio_config(GPIOA, 7u, CFG_OUT_50M);

    RX_CH.CCR = 0u;
    TX_CH.CCR = 0u;
    DMA1->IFCR = DMA_IFCR_ALL(2) | DMA_IFCR_ALL(3);
    SPI1->CR2 = 0u;
    SPI1->CR1 = cr1;            /* SPE = 0 */
}
