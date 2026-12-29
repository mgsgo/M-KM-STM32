/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * board_pins.h - pin assignment, UART channel mapping, GPIO mode nibbles
 * and firmware timing constants for STM32F103C8 "Blue Pill" class boards.
 *
 * Sources: docs/spec/00-overview.md section 2, 02, 03, 05, 06.
 * Link timings shared with the host (LINK_BEAT, link timeout, ...) live in
 * wire_protocol.h; they are not repeated here.
 *
 * Pins are given as (port, pin number). Port letters map to the GPIOx
 * blocks in mcu_regs.h.
 */
#ifndef KM_BOARD_PINS_H
#define KM_BOARD_PINS_H

/* ---- Port identifiers --------------------------------------------------- */
#define KM_PORT_A 0u
#define KM_PORT_B 1u
#define KM_PORT_C 2u

/* ---- Role strap --------------------------------------------------------- */
/* Input with pull-up, read once at power-up: low = MASTER, open = SLAVE. */
#define KM_PIN_ROLE_PORT        KM_PORT_B
#define KM_PIN_ROLE             8u
#define KM_ROLE_SETTLE_MS       2u    /* after enabling the pull-up */
#define KM_ROLE_SAMPLES         5u    /* 1 ms apart */
#define KM_ROLE_SAMPLE_GAP_MS   1u
#define KM_ROLE_MASTER_MIN_LOW  3u    /* >= 3 low samples => MASTER */

/* ---- LED: PC13, active low ("lit" = output low) ------------------------- */
#define KM_PIN_LED_PORT         KM_PORT_C
#define KM_PIN_LED              13u

/* ---- USB ---------------------------------------------------------------- */
#define KM_PIN_USB_PORT         KM_PORT_A
#define KM_PIN_USB_DM           11u
#define KM_PIN_USB_DP           12u   /* fixed 1.5k pull-up on the board */
#define KM_USB_DP_PULSE_APP_MS  10u   /* application start (spec 02/05) */
#define KM_USB_DP_PULSE_BOOT_MS 20u   /* bootloader start and before reset */

/* ---- SWD (reserved, do not reconfigure) --------------------------------- */
#define KM_PIN_SWDIO            13u   /* PA13 */
#define KM_PIN_SWCLK            14u   /* PA14 */

/* ---- Bootloader button: PB13 to GND, sampled only by the bootloader ----- */
#define KM_PIN_BOOTBTN_PORT     KM_PORT_B
#define KM_PIN_BOOTBTN          13u
#define KM_BOOTBTN_SETTLE_LOOPS 4000u /* busy loop at 8 MHz, about 1-3 ms */

/* ---- MASTER target buttons (to GND, internal pull-up, all on GPIOB) ----- */
#define KM_PIN_BTN_PORT         KM_PORT_B
#define KM_PIN_BTN_PCA          9u    /* target 0 */
#define KM_PIN_BTN_SLAVE1       5u
#define KM_PIN_BTN_SLAVE2       14u
#define KM_PIN_BTN_SLAVE3       15u
#define KM_KEY_SETTLE_MS      20u

/* ---- UART channels -------------------------------------------------------
 * ch1 = USART1 PA9/PA10  (APB2 clock) : SLAVE's only UART; MASTER -> SLAVE1
 * ch2 = USART2 PA2/PA3   (APB1 clock) : MASTER -> SLAVE2
 * ch3 = USART3 PB10/PB11 (APB1 clock) : MASTER -> SLAVE3
 * 1 Mbit/s 8N1, no flow control. TX/RX crossed between boards. */
#define KM_UART_CH_COUNT        3u

#define KM_UART1_PORT           KM_PORT_A
#define KM_UART1_TX             9u
#define KM_UART1_RX             10u
#define KM_UART1_IRQN           37u

#define KM_UART2_PORT           KM_PORT_A
#define KM_UART2_TX             2u
#define KM_UART2_RX             3u
#define KM_UART2_IRQN           38u

#define KM_UART3_PORT           KM_PORT_B
#define KM_UART3_TX             10u
#define KM_UART3_RX             11u
#define KM_UART3_IRQN           39u

/* USART_BRR = (pclk + baud/2) / baud for 1 Mbit/s */
#define KM_UART_BRR(bus_hz, baud) (((bus_hz) + (baud) / 2u) / (baud))
#define KM_BRR_1M_AT_72MHZ      72u   /* USART1, HSE */
#define KM_BRR_1M_AT_36MHZ      36u   /* USART2/3, HSE */
#define KM_BRR_1M_AT_48MHZ      48u   /* USART1, HSI fallback */
#define KM_BRR_1M_AT_24MHZ      24u   /* USART2/3, HSI fallback */

/* Ring buffers per channel (powers of two, free-running indices). */
#define KM_UART_TX_RING_SIZE    512u
#define KM_UART_RX_RING_SIZE    256u
/* MASTER USB OUT flow control: re-arm EP1 only if every TX ring has at
 * least this much free space. */
#define KM_UART_TX_MIN_FREE     128u

/* ---- GPIO CRL/CRH 4-bit configuration nibbles (CNF[1:0]:MODE[1:0]) ------ */
#define KM_GPIO_CFG_IN_ANALOG   0x0u
#define KM_GPIO_CFG_IN_FLOAT    0x4u  /* also used to "gate off" a UART TX pin */
#define KM_GPIO_CFG_IN_PULL     0x8u  /* pull-up when ODR bit = 1 */
#define KM_GPIO_CFG_OUT_PP_2MHZ 0x2u
#define KM_GPIO_CFG_AF_PP_50MHZ 0xBu

/* ---- Clocks ------------------------------------------------------------- */
#define KM_HSE_HZ               8000000ul
#define KM_SYSCLK_HSE_HZ        72000000ul  /* HSE x 9 */
#define KM_SYSCLK_HSI_HZ        48000000ul  /* HSI/2 x 12 fallback */
#define KM_HSE_STARTUP_POLLS    100000ul
#define KM_RCC_CFGR_HSE_PLL     0x001D8400ul /* PLLMUL9, PLLSRC=HSE, PPRE1/2, ADC/6, USB/1.5 */
#define KM_RCC_CFGR_HSI_PLL     0x00688400ul /* PLLMUL12, PLLSRC=HSI/2, PPRE1/2, ADC/6, USB/1 */
#define KM_FLASH_ACR_VALUE      0x00000012ul /* prefetch on, 2 wait states */
#define KM_SYSTICK_1MS_RELOAD(hz) ((hz) / 1000u - 1u) /* 71999 / 47999 */

/* ---- Application timing (ms unless noted) -------------------------------- */
#define KM_BOOT_ENTRY_DELAY_MS      20u  /* MASTER_TO_BOOT / SLAVE_TO_BOOT / 0xB1 */
#define KM_BOOT_ENTRY_ALLUP_WAIT_MS 10u  /* MASTER: busy-wait after ALL_UP */
#define KM_REJECT_FLASH_MS          400u /* MASTER LED fast flash after reject */
#define KM_REJECT_FLASH_HALF_MS     50u
#define KM_TRAFFIC_LED_MS           20u  /* LED blink-off / flash on traffic */
#define KM_LED_SLOW_HALF_MS         500u /* 1 Hz blink */
#define KM_BACK_TO_PCA_WINDOW_MS    300u /* SLAVE: max repeat time */
#define KM_BACK_TO_PCA_REPEAT_MS    50u  /* SLAVE: aligned repeat period */

/* ---- Bootloader timing ----------------------------------------------------- */
#define KM_DFU_LED_IDLE_HALF_MS     500u /* toggle period in dfuIDLE */
#define KM_DFU_LED_BUSY_HALF_MS     50u  /* toggle period in any other state */
#define KM_DFU_RESET_DELAY_MS       200u /* after DETACH / manifestation */

/* ---- SLAVE report queue depths -------------------------------------------- */
#define KM_SLAVE_KBD_QUEUE_DEPTH      16u
#define KM_SLAVE_MOUSE_QUEUE_DEPTH    16u
#define KM_SLAVE_CONSUMER_QUEUE_DEPTH 8u

#endif /* KM_BOARD_PINS_H */
