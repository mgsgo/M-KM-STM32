/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * irq_handlers.h - exception and interrupt handlers referenced by the
 * vector table in startup.c.
 */
#ifndef APP_IRQ_HANDLERS_H
#define APP_IRQ_HANDLERS_H

void Reset_Handler(void);
void Trap_Handler(void);
void Unused_Handler(void);
void SysTick_Handler(void);
void USART1_IRQHandler(void);
void USART2_IRQHandler(void);
void USART3_IRQHandler(void);

#endif /* APP_IRQ_HANDLERS_H */
