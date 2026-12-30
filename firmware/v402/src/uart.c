/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * uart.c - USART1..3 driver.
 *
 * Rings: TX 512 bytes, RX 256 bytes per channel, free-running 16-bit
 * indices (sizes are powers of two). The producer of each ring publishes its
 * index after the data, behind a memory barrier.
 *
 * The TX pin of a channel can be "gated": switched to a floating input so an
 * idle-high line cannot feed an unpowered peer through its RX protection
 * diode. Gating does not stop the USART: queued bytes are still shifted
 * out, they are only lost on the floating pin.
 */
#include <stdint.h>

#include "mcu_regs.h"
#include "board_pins.h"
#include "wire_protocol.h"
#include "irq_handlers.h"
#include "clock.h"
#include "board.h"
#include "uart.h"

#define TX_MASK (KM_UART_TX_RING_SIZE - 1u)
#define RX_MASK (KM_UART_RX_RING_SIZE - 1u)

#if (KM_UART_TX_RING_SIZE & TX_MASK) != 0u || (KM_UART_RX_RING_SIZE & RX_MASK) != 0u
#error "UART ring sizes must be powers of two"
#endif

struct serport_hw {
    USART_TypeDef *regs;
    GPIO_TypeDef *gpio;
    uint8_t tx_pin;
    uint8_t rx_pin;
    uint8_t irqn;
    uint8_t on_apb2;
};

struct serport_ring {
    volatile uint16_t tx_wr;   /* written by the main loop */
    volatile uint16_t tx_rd;   /* written by the ISR */
    volatile uint16_t rx_wr;   /* written by the ISR */
    volatile uint16_t rx_rd;   /* written by the main loop */
    uint8_t tx_enabled;
    uint8_t tx_store[KM_UART_TX_RING_SIZE];
    uint8_t rx_store[KM_UART_RX_RING_SIZE];
};

static const struct serport_hw s_ports[SERPORT_COUNT] = {
    { USART1, GPIOA, KM_UART1_TX, KM_UART1_RX, KM_UART1_IRQN, 1u },
    { USART2, GPIOA, KM_UART2_TX, KM_UART2_RX, KM_UART2_IRQN, 0u },
    { USART3, GPIOB, KM_UART3_TX, KM_UART3_RX, KM_UART3_IRQN, 0u },
};

static struct serport_ring s_rings[SERPORT_COUNT];

static inline void barrier(void)
{
    __asm__ volatile ("dmb" ::: "memory");
}

static inline uint32_t irq_save(void)
{
    uint32_t primask;
    __asm__ volatile ("mrs %0, primask\n\tcpsid i" : "=r"(primask) :: "memory");
    return primask;
}

static inline void irq_restore(uint32_t primask)
{
    __asm__ volatile ("msr primask, %0" :: "r"(primask) : "memory");
}

void serport_open(unsigned ch)
{
    const struct serport_hw *p = &s_ports[ch];
    struct serport_ring *r = &s_rings[ch];
    uint32_t pclk;

    if (p->on_apb2) {
        RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_USART1EN;
        pclk = clock_pclk2_hz();
    } else {
        RCC->APB2ENR |= (p->gpio == GPIOA) ? RCC_APB2ENR_IOPAEN : RCC_APB2ENR_IOPBEN;
        RCC->APB1ENR |= (p->regs == USART2) ? RCC_APB1ENR_USART2EN : RCC_APB1ENR_USART3EN;
        pclk = clock_pclk1_hz();
    }

    r->tx_wr = r->tx_rd = 0u;
    r->rx_wr = r->rx_rd = 0u;

    /* TX starts gated off (floating input); RX idles high via pull-up. */
    gpio_config(p->gpio, p->tx_pin, KM_GPIO_CFG_IN_FLOAT);
    r->tx_enabled = 0u;
    gpio_input_pullup(p->gpio, p->rx_pin);

    p->regs->BRR = KM_UART_BRR(pclk, KM_LINK_BAUD);
    p->regs->CR2 = 0u;
    p->regs->CR3 = 0u;
    p->regs->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;
    NVIC_ENABLE_IRQ(p->irqn);
}

int serport_put(unsigned ch, const uint8_t *data, unsigned n)
{
    struct serport_ring *r = &s_rings[ch];
    uint16_t wr = r->tx_wr;
    const uint8_t *end = data + n;
    uint32_t key;

    if (n > serport_space(ch))
        return 0;                     /* all or nothing */
    while (data != end) {
        r->tx_store[wr & TX_MASK] = *data++;
        wr = (uint16_t)(wr + 1u);
    }
    barrier();
    r->tx_wr = wr;

    key = irq_save();
    s_ports[ch].regs->CR1 |= USART_CR1_TXEIE;
    irq_restore(key);
    return 1;
}

unsigned serport_space(unsigned ch)
{
    const struct serport_ring *r = &s_rings[ch];
    uint16_t used = (uint16_t)(r->tx_wr - r->tx_rd);
    return KM_UART_TX_RING_SIZE - used;
}

int serport_get(unsigned ch, uint8_t *byte)
{
    struct serport_ring *r = &s_rings[ch];
    uint16_t tail = r->rx_rd;

    if (tail == r->rx_wr)
        return 0;
    *byte = r->rx_store[tail & RX_MASK];
    barrier();
    r->rx_rd = (uint16_t)(tail + 1u);
    return 1;
}

void serport_gate(unsigned ch, int enable)
{
    const struct serport_hw *p = &s_ports[ch];
    gpio_config(p->gpio, p->tx_pin,
                enable ? KM_GPIO_CFG_AF_PP_50MHZ : KM_GPIO_CFG_IN_FLOAT);
    s_rings[ch].tx_enabled = enable ? 1u : 0u;
}

int serport_gated(unsigned ch)
{
    return s_rings[ch].tx_enabled;
}

int serport_drained(unsigned ch)
{
    const struct serport_ring *r = &s_rings[ch];
    return r->tx_wr == r->tx_rd &&
           (s_ports[ch].regs->SR & USART_SR_TC) != 0u;
}

/* Shared interrupt body. */
static void serport_irq(unsigned ch)
{
    USART_TypeDef *u = s_ports[ch].regs;
    struct serport_ring *r = &s_rings[ch];
    uint32_t sr = u->SR;

    if ((sr & (USART_SR_RXNE | USART_SR_ORE)) != 0u) {
        uint8_t b = (uint8_t)u->DR;          /* also clears ORE */
        uint16_t head = r->rx_wr;
        if ((uint16_t)(head - r->rx_rd) < KM_UART_RX_RING_SIZE) {
            r->rx_store[head & RX_MASK] = b;
            barrier();
            r->rx_wr = (uint16_t)(head + 1u);
        }
    }

    if ((u->CR1 & USART_CR1_TXEIE) != 0u && (sr & USART_SR_TXE) != 0u) {
        uint16_t tail = r->tx_rd;
        if (tail != r->tx_wr) {
            u->DR = r->tx_store[tail & TX_MASK];
            r->tx_rd = (uint16_t)(tail + 1u);
        } else {
            u->CR1 &= ~USART_CR1_TXEIE;
        }
    }
}

void USART1_IRQHandler(void)
{
    serport_irq(0u);
}

void USART2_IRQHandler(void)
{
    serport_irq(1u);
}

void USART3_IRQHandler(void)
{
    serport_irq(2u);
}
