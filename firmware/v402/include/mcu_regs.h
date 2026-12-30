/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * mcu_regs.h - minimal STM32F103 (medium density) register map for the
 * bootloader and the application.
 *
 * Written from the public reference manual ST RM0008 and the ARM Cortex-M3
 * architecture. Register and bit names follow RM0008 / ARMv7-M naming
 * (block name prefix + register + bit), e.g. RCC_CR_HSEON, USB_ISTR_CTR.
 * Only what this project uses is defined; this is not a full device header.
 *
 * Freestanding C99. Each peripheral is a struct of volatile 32-bit registers
 * placed at its base address with a cast macro (RCC->CR, GPIOB->IDR, ...).
 */
#ifndef KM_MCU_REGS_H
#define KM_MCU_REGS_H

#include <stdint.h>

#define KM_REG volatile uint32_t

/* ======================================================================
 * Base addresses
 * ==================================================================== */
#define USART2_BASE   0x40004400ul
#define USART3_BASE   0x40004800ul
#define USB_BASE      0x40005C00ul  /* USB device registers */
#define USB_PMA_BASE  0x40006000ul  /* 512 B packet memory, see USB_PMA_* */
#define BKP_BASE      0x40006C00ul
#define PWR_BASE      0x40007000ul
#define AFIO_BASE     0x40010000ul
#define GPIOA_BASE    0x40010800ul
#define GPIOB_BASE    0x40010C00ul
#define GPIOC_BASE    0x40011000ul
#define ADC1_BASE     0x40012400ul
#define USART1_BASE   0x40013800ul
#define RCC_BASE      0x40021000ul
#define FLASH_R_BASE  0x40022000ul  /* flash interface registers */
#define SYSTICK_BASE  0xE000E010ul
#define NVIC_BASE     0xE000E100ul
#define SCB_BASE      0xE000ED00ul
#define DBGMCU_BASE   0xE0042000ul

/* System memory: flash size and unique device ID */
#define FSIZE_ADDR    0x1FFFF7E0ul  /* 16 bit, flash size in KB */
#define UID_BASE      0x1FFFF7E8ul  /* 3 x 32 bit, 96-bit unique ID */
#define FSIZE_KB      (*(volatile const uint16_t *)FSIZE_ADDR)
#define UID_W0        (*(volatile const uint32_t *)(UID_BASE + 0u))
#define UID_W1        (*(volatile const uint32_t *)(UID_BASE + 4u))
#define UID_W2        (*(volatile const uint32_t *)(UID_BASE + 8u))

/* ======================================================================
 * RCC - reset and clock control
 * ==================================================================== */
typedef struct {
    KM_REG CR;        /* 0x00 */
    KM_REG CFGR;      /* 0x04 */
    KM_REG CIR;       /* 0x08 */
    KM_REG APB2RSTR;  /* 0x0C */
    KM_REG APB1RSTR;  /* 0x10 */
    KM_REG AHBENR;    /* 0x14 */
    KM_REG APB2ENR;   /* 0x18 */
    KM_REG APB1ENR;   /* 0x1C */
    KM_REG BDCR;      /* 0x20 */
    KM_REG CSR;       /* 0x24 */
} RCC_TypeDef;
#define RCC ((RCC_TypeDef *)RCC_BASE)

#define RCC_CR_HSION        (1ul << 0)
#define RCC_CR_HSIRDY       (1ul << 1)
#define RCC_CR_HSEON        (1ul << 16)
#define RCC_CR_HSERDY       (1ul << 17)
#define RCC_CR_HSEBYP       (1ul << 18)
#define RCC_CR_CSSON        (1ul << 19)
#define RCC_CR_PLLON        (1ul << 24)
#define RCC_CR_PLLRDY       (1ul << 25)

#define RCC_CFGR_SW_Msk     (3ul << 0)
#define RCC_CFGR_SW_HSI     (0ul << 0)
#define RCC_CFGR_SW_HSE     (1ul << 0)
#define RCC_CFGR_SW_PLL     (2ul << 0)
#define RCC_CFGR_SWS_Msk    (3ul << 2)
#define RCC_CFGR_SWS_PLL    (2ul << 2)
#define RCC_CFGR_HPRE_Pos   4u
#define RCC_CFGR_PPRE1_Pos  8u
#define RCC_CFGR_PPRE1_DIV2 (4ul << 8)
#define RCC_CFGR_PPRE2_Pos  11u
#define RCC_CFGR_ADCPRE_Pos 14u
#define RCC_CFGR_ADCPRE_DIV6 (2ul << 14)
#define RCC_CFGR_PLLSRC     (1ul << 16)   /* 1 = HSE, 0 = HSI/2 */
#define RCC_CFGR_PLLXTPRE   (1ul << 17)
#define RCC_CFGR_PLLMUL_Pos 18u           /* value = multiplier - 2 */
#define RCC_CFGR_PLLMUL9    (7ul << 18)
#define RCC_CFGR_PLLMUL12   (10ul << 18)
#define RCC_CFGR_USBPRE     (1ul << 22)   /* 1 = PLL/1, 0 = PLL/1.5 */

#define RCC_APB2ENR_AFIOEN   (1ul << 0)
#define RCC_APB2ENR_IOPAEN   (1ul << 2)
#define RCC_APB2ENR_IOPBEN   (1ul << 3)
#define RCC_APB2ENR_IOPCEN   (1ul << 4)
#define RCC_APB2ENR_ADC1EN   (1ul << 9)
#define RCC_APB2ENR_USART1EN (1ul << 14)

#define RCC_APB1ENR_USART2EN (1ul << 17)
#define RCC_APB1ENR_USART3EN (1ul << 18)
#define RCC_APB1ENR_USBEN    (1ul << 23)
#define RCC_APB1ENR_BKPEN    (1ul << 27)
#define RCC_APB1ENR_PWREN    (1ul << 28)

#define RCC_CSR_LSION        (1ul << 0)
#define RCC_CSR_RMVF         (1ul << 24)
#define RCC_CSR_PINRSTF      (1ul << 26)
#define RCC_CSR_PORRSTF      (1ul << 27)
#define RCC_CSR_SFTRSTF      (1ul << 28)
#define RCC_CSR_IWDGRSTF     (1ul << 29)
#define RCC_CSR_WWDGRSTF     (1ul << 30)
#define RCC_CSR_LPWRRSTF     (1ul << 31)

/* ======================================================================
 * FLASH - flash memory interface
 * ==================================================================== */
typedef struct {
    KM_REG ACR;       /* 0x00 */
    KM_REG KEYR;      /* 0x04 */
    KM_REG OPTKEYR;   /* 0x08 */
    KM_REG SR;        /* 0x0C */
    KM_REG CR;        /* 0x10 */
    KM_REG AR;        /* 0x14 */
    KM_REG RESERVED0; /* 0x18 */
    KM_REG OBR;       /* 0x1C */
    KM_REG WRPR;      /* 0x20 */
} FLASH_TypeDef;
#define FLASH ((FLASH_TypeDef *)FLASH_R_BASE)

#define FLASH_ACR_LATENCY_Msk (7ul << 0)
#define FLASH_ACR_LATENCY_2   (2ul << 0)
#define FLASH_ACR_HLFCYA      (1ul << 3)
#define FLASH_ACR_PRFTBE      (1ul << 4)
#define FLASH_ACR_PRFTBS      (1ul << 5)

#define FLASH_KEY1            0x45670123ul
#define FLASH_KEY2            0xCDEF89ABul

#define FLASH_SR_BSY          (1ul << 0)
#define FLASH_SR_PGERR        (1ul << 2)
#define FLASH_SR_WRPRTERR     (1ul << 4)
#define FLASH_SR_EOP          (1ul << 5)

#define FLASH_CR_PG           (1ul << 0)
#define FLASH_CR_PER          (1ul << 1)
#define FLASH_CR_MER          (1ul << 2)
#define FLASH_CR_OPTPG        (1ul << 4)
#define FLASH_CR_OPTER        (1ul << 5)
#define FLASH_CR_STRT         (1ul << 6)
#define FLASH_CR_LOCK         (1ul << 7)

/* ======================================================================
 * GPIO and AFIO
 * ==================================================================== */
typedef struct {
    KM_REG CRL;       /* 0x00 pins 0..7, 4 bits each (CNF:MODE) */
    KM_REG CRH;       /* 0x04 pins 8..15 */
    KM_REG IDR;       /* 0x08 */
    KM_REG ODR;       /* 0x0C */
    KM_REG BSRR;      /* 0x10 low half sets, high half resets */
    KM_REG BRR;       /* 0x14 resets */
    KM_REG LCKR;      /* 0x18 */
} GPIO_TypeDef;
#define GPIOA ((GPIO_TypeDef *)GPIOA_BASE)
#define GPIOB ((GPIO_TypeDef *)GPIOB_BASE)
#define GPIOC ((GPIO_TypeDef *)GPIOC_BASE)

/* Shift of pin n's nibble inside CRL (n < 8) or CRH (n >= 8). */
#define GPIO_CR_SHIFT(n)      ((((unsigned)(n)) & 7u) * 4u)

typedef struct {
    KM_REG EVCR;      /* 0x00 */
    KM_REG MAPR;      /* 0x04 */
    KM_REG EXTICR[4]; /* 0x08..0x14 */
    KM_REG RESERVED0; /* 0x18 */
    KM_REG MAPR2;     /* 0x1C */
} AFIO_TypeDef;
#define AFIO ((AFIO_TypeDef *)AFIO_BASE)

#define AFIO_MAPR_SWJ_CFG_Msk       (7ul << 24)
#define AFIO_MAPR_SWJ_CFG_JTAGDISABLE (2ul << 24) /* SWD only */

/* ======================================================================
 * USART1..3
 * ==================================================================== */
typedef struct {
    KM_REG SR;        /* 0x00 */
    KM_REG DR;        /* 0x04 */
    KM_REG BRR;       /* 0x08 */
    KM_REG CR1;       /* 0x0C */
    KM_REG CR2;       /* 0x10 */
    KM_REG CR3;       /* 0x14 */
    KM_REG GTPR;      /* 0x18 */
} USART_TypeDef;
#define USART1 ((USART_TypeDef *)USART1_BASE)
#define USART2 ((USART_TypeDef *)USART2_BASE)
#define USART3 ((USART_TypeDef *)USART3_BASE)

#define USART_SR_PE       (1ul << 0)
#define USART_SR_FE       (1ul << 1)
#define USART_SR_NE       (1ul << 2)
#define USART_SR_ORE      (1ul << 3)
#define USART_SR_IDLE     (1ul << 4)
#define USART_SR_RXNE     (1ul << 5)
#define USART_SR_TC       (1ul << 6)
#define USART_SR_TXE      (1ul << 7)

#define USART_CR1_SBK     (1ul << 0)
#define USART_CR1_RWU     (1ul << 1)
#define USART_CR1_RE      (1ul << 2)
#define USART_CR1_TE      (1ul << 3)
#define USART_CR1_IDLEIE  (1ul << 4)
#define USART_CR1_RXNEIE  (1ul << 5)
#define USART_CR1_TCIE    (1ul << 6)
#define USART_CR1_TXEIE   (1ul << 7)
#define USART_CR1_PEIE    (1ul << 8)
#define USART_CR1_PS      (1ul << 9)
#define USART_CR1_PCE     (1ul << 10)
#define USART_CR1_M       (1ul << 12)
#define USART_CR1_UE      (1ul << 13)

/* ======================================================================
 * USB full-speed device
 * ==================================================================== */
typedef struct {
    KM_REG EPR[8];    /* 0x00..0x1C  USB_EP0R..USB_EP7R */
    KM_REG RESERVED0[8]; /* 0x20..0x3C */
    KM_REG CNTR;      /* 0x40 */
    KM_REG ISTR;      /* 0x44 */
    KM_REG FNR;       /* 0x48 */
    KM_REG DADDR;     /* 0x4C */
    KM_REG BTABLE;    /* 0x50 */
} USB_TypeDef;
#define USB ((USB_TypeDef *)USB_BASE)

#define USB_CNTR_FRES     (1ul << 0)
#define USB_CNTR_PDWN     (1ul << 1)
#define USB_CNTR_LP_MODE  (1ul << 2)
#define USB_CNTR_FSUSP    (1ul << 3)
#define USB_CNTR_RESUME   (1ul << 4)
#define USB_CNTR_ESOFM    (1ul << 8)
#define USB_CNTR_SOFM     (1ul << 9)
#define USB_CNTR_RESETM   (1ul << 10)
#define USB_CNTR_SUSPM    (1ul << 11)
#define USB_CNTR_WKUPM    (1ul << 12)
#define USB_CNTR_ERRM     (1ul << 13)
#define USB_CNTR_PMAOVRM  (1ul << 14)
#define USB_CNTR_CTRM     (1ul << 15)

/* ISTR flags are cleared by writing 0 (write 1 to the others). */
#define USB_ISTR_EP_ID_Msk (0xFul << 0)
#define USB_ISTR_DIR      (1ul << 4)
#define USB_ISTR_ESOF     (1ul << 8)
#define USB_ISTR_SOF      (1ul << 9)
#define USB_ISTR_RESET    (1ul << 10)
#define USB_ISTR_SUSP     (1ul << 11)
#define USB_ISTR_WKUP     (1ul << 12)
#define USB_ISTR_ERR      (1ul << 13)
#define USB_ISTR_PMAOVR   (1ul << 14)
#define USB_ISTR_CTR      (1ul << 15)

#define USB_DADDR_ADD_Msk (0x7Ful << 0)
#define USB_DADDR_EF      (1ul << 7)

/* USB_EPnR fields.
 *  - CTR_RX / CTR_TX: read/clear-only; write 0 clears, write 1 keeps.
 *  - DTOG_RX, STAT_RX, DTOG_TX, STAT_TX: toggle on write of 1, keep on 0.
 *  - address field, endpoint type and kind bits: plain read/write.
 * USB_EPR_RW_KEEP is the set of plain read/write bits; a "keep everything"
 * write is (reg & USB_EPR_RW_KEEP) | USB_EPR_CTR_RX | USB_EPR_CTR_TX. */
#define USB_EPR_EA_Msk        (0xFul << 0)
#define USB_EPR_STAT_TX_Msk   (3ul << 4)
#define USB_EPR_STAT_TX_Pos   4u
#define USB_EPR_DTOG_TX       (1ul << 6)
#define USB_EPR_CTR_TX        (1ul << 7)
#define USB_EPR_EP_KIND       (1ul << 8)
#define USB_EPR_EP_TYPE_Msk   (3ul << 9)
#define USB_EPR_SETUP         (1ul << 11)
#define USB_EPR_STAT_RX_Msk   (3ul << 12)
#define USB_EPR_STAT_RX_Pos   12u
#define USB_EPR_DTOG_RX       (1ul << 14)
#define USB_EPR_CTR_RX        (1ul << 15)

#define USB_EPR_RW_KEEP  (USB_EPR_EA_Msk | USB_EPR_EP_KIND | USB_EPR_EP_TYPE_Msk)
#define USB_EPR_TOGGLE_ALL (USB_EPR_STAT_TX_Msk | USB_EPR_DTOG_TX | \
                            USB_EPR_STAT_RX_Msk | USB_EPR_DTOG_RX)

#define USB_EP_TYPE_BULK      (0ul << 9)
#define USB_EP_TYPE_CONTROL   (1ul << 9)
#define USB_EP_TYPE_ISO       (2ul << 9)
#define USB_EP_TYPE_INTERRUPT (3ul << 9)

/* STAT values (unshifted, 2 bits) */
#define USB_EP_STAT_DISABLED  0u
#define USB_EP_STAT_STALL     1u
#define USB_EP_STAT_NAK       2u
#define USB_EP_STAT_VALID     3u

/* Packet memory (PMA): 512 bytes seen by the USB core as 16-bit cells; the
 * CPU sees each 16-bit cell on a 32-bit stride. A USB-side byte offset `off`
 * (even) is at CPU address USB_PMA_BASE + 2 * off, low 16 bits only. */
#define USB_PMA_SIZE          512u
#define USB_PMA_ADDR(off)     (USB_PMA_BASE + 2ul * (uint32_t)(off))
#define USB_PMA_HWORD(off)    (*(volatile uint32_t *)USB_PMA_ADDR(off))

/* Buffer descriptor table (BTABLE = 0): endpoint n entries at USB byte
 * offsets n*8 + 0/2/4/6 (= PMA 16-bit word n*4 + 0..3). */
#define USB_BT_ADDR_TX(n)     ((unsigned)(n) * 8u + 0u)
#define USB_BT_COUNT_TX(n)    ((unsigned)(n) * 8u + 2u)
#define USB_BT_ADDR_RX(n)     ((unsigned)(n) * 8u + 4u)
#define USB_BT_COUNT_RX(n)    ((unsigned)(n) * 8u + 6u)

#define USB_COUNT_RX_BLSIZE   (1u << 15)
#define USB_COUNT_RX_NUMBLK_Pos 10u
#define USB_COUNT_RX_CNT_Msk  0x03FFu
#define USB_COUNT_RX_64B      0x8400u   /* 2 blocks of 32 bytes (large-block bit set) */

/* ======================================================================
 * BKP and PWR
 * ==================================================================== */
typedef struct {
    KM_REG RESERVED0; /* 0x00 */
    KM_REG DR1;       /* 0x04  entry-request marker */
    KM_REG DR2;       /* 0x08  boot-pending marker */
    KM_REG DR3;       /* 0x0C */
    KM_REG DR4;       /* 0x10 */
    KM_REG DR5;       /* 0x14 */
    KM_REG DR6;       /* 0x18 */
    KM_REG DR7;       /* 0x1C */
    KM_REG DR8;       /* 0x20 */
    KM_REG DR9;       /* 0x24 */
    KM_REG DR10;      /* 0x28 */
    KM_REG RTCCR;     /* 0x2C */
    KM_REG CR;        /* 0x30 */
    KM_REG CSR;       /* 0x34 */
} BKP_TypeDef;
#define BKP ((BKP_TypeDef *)BKP_BASE)

typedef struct {
    KM_REG CR;        /* 0x00 */
    KM_REG CSR;       /* 0x04 */
} PWR_TypeDef;
#define PWR ((PWR_TypeDef *)PWR_BASE)

#define PWR_CR_DBP        (1ul << 8)

/* ======================================================================
 * ADC1 (used for entropy from the internal temperature sensor)
 * ==================================================================== */
typedef struct {
    KM_REG SR;        /* 0x00 */
    KM_REG CR1;       /* 0x04 */
    KM_REG CR2;       /* 0x08 */
    KM_REG SMPR1;     /* 0x0C channels 10..17 */
    KM_REG SMPR2;     /* 0x10 channels 0..9 */
    KM_REG JOFR[4];   /* 0x14..0x20 */
    KM_REG HTR;       /* 0x24 */
    KM_REG LTR;       /* 0x28 */
    KM_REG SQR1;      /* 0x2C */
    KM_REG SQR2;      /* 0x30 */
    KM_REG SQR3;      /* 0x34 */
    KM_REG JSQR;      /* 0x38 */
    KM_REG JDR[4];    /* 0x3C..0x48 */
    KM_REG DR;        /* 0x4C */
} ADC_TypeDef;
#define ADC1 ((ADC_TypeDef *)ADC1_BASE)

#define ADC_SR_EOC        (1ul << 1)
#define ADC_CR2_ADON      (1ul << 0)
#define ADC_CR2_CONT      (1ul << 1)
#define ADC_CR2_CAL       (1ul << 2)
#define ADC_CR2_RSTCAL    (1ul << 3)
#define ADC_CR2_ALIGN     (1ul << 11)
#define ADC_CR2_EXTSEL_SWSTART (7ul << 17)
#define ADC_CR2_EXTTRIG   (1ul << 20)
#define ADC_CR2_JSWSTART  (1ul << 21)
#define ADC_CR2_SWSTART   (1ul << 22)
#define ADC_CR2_TSVREFE   (1ul << 23)
#define ADC_CHANNEL_TEMP  16u
#define ADC_CHANNEL_VREFINT 17u

/* ======================================================================
 * Cortex-M3 core: SysTick, NVIC, SCB
 * ==================================================================== */
typedef struct {
    KM_REG CTRL;      /* 0x00 (SYST_CSR) */
    KM_REG LOAD;      /* 0x04 (SYST_RVR) */
    KM_REG VAL;       /* 0x08 (SYST_CVR) */
    KM_REG CALIB;     /* 0x0C */
} SysTick_TypeDef;
#define SysTick ((SysTick_TypeDef *)SYSTICK_BASE)

#define SysTick_CTRL_ENABLE    (1ul << 0)
#define SysTick_CTRL_TICKINT   (1ul << 1)
#define SysTick_CTRL_CLKSOURCE (1ul << 2)   /* 1 = core clock */
#define SysTick_CTRL_COUNTFLAG (1ul << 16)

typedef struct {
    KM_REG ISER[8];         /* 0x000 */
    KM_REG RESERVED0[24];
    KM_REG ICER[8];         /* 0x080 */
    KM_REG RESERVED1[24];
    KM_REG ISPR[8];         /* 0x100 */
    KM_REG RESERVED2[24];
    KM_REG ICPR[8];         /* 0x180 */
    KM_REG RESERVED3[24];
    KM_REG IABR[8];         /* 0x200 */
    KM_REG RESERVED4[56];
    volatile uint8_t IP[240]; /* 0x300 priority bytes */
} NVIC_TypeDef;
#define NVIC ((NVIC_TypeDef *)NVIC_BASE)

/* Enable / disable external interrupt n (0..67 on this device). */
#define NVIC_ENABLE_IRQ(n)  (NVIC->ISER[(unsigned)(n) >> 5] = 1ul << ((unsigned)(n) & 31u))
#define NVIC_DISABLE_IRQ(n) (NVIC->ICER[(unsigned)(n) >> 5] = 1ul << ((unsigned)(n) & 31u))

typedef struct {
    KM_REG CPUID;     /* 0x00 */
    KM_REG ICSR;      /* 0x04 */
    KM_REG VTOR;      /* 0x08 */
    KM_REG AIRCR;     /* 0x0C */
    KM_REG SCR;       /* 0x10 */
    KM_REG CCR;       /* 0x14 */
    volatile uint8_t SHP[12]; /* 0x18 system handler priorities */
    KM_REG SHCSR;     /* 0x24 */
    KM_REG CFSR;      /* 0x28 */
    KM_REG HFSR;      /* 0x2C */
    KM_REG DFSR;      /* 0x30 */
    KM_REG MMFAR;     /* 0x34 */
    KM_REG BFAR;      /* 0x38 */
    KM_REG AFSR;      /* 0x3C */
} SCB_TypeDef;
#define SCB ((SCB_TypeDef *)SCB_BASE)

#define SCB_VTOR_ADDR         0xE000ED08ul
#define SCB_AIRCR_VECTKEY     (0x05FAul << 16)
#define SCB_AIRCR_SYSRESETREQ (1ul << 2)
#define SCB_AIRCR_RESET_VALUE (SCB_AIRCR_VECTKEY | SCB_AIRCR_SYSRESETREQ) /* 0x05FA0004 */

/* ======================================================================
 * DBGMCU
 * ==================================================================== */
typedef struct {
    KM_REG IDCODE;    /* 0x00 */
    KM_REG CR;        /* 0x04 */
} DBGMCU_TypeDef;
#define DBGMCU ((DBGMCU_TypeDef *)DBGMCU_BASE)

#define DBGMCU_CR_DBG_SLEEP     (1ul << 0)
#define DBGMCU_CR_DBG_STOP      (1ul << 1)
#define DBGMCU_CR_DBG_STANDBY   (1ul << 2)
#define DBGMCU_CR_DBG_IWDG_STOP (1ul << 8)
#define DBGMCU_CR_DBG_WWDG_STOP (1ul << 9)

/* ======================================================================
 * IRQ numbers used by this project (RM0008 vector table, connectivity-
 * independent part)
 * ==================================================================== */
#define USB_LP_CAN1_RX0_IRQn 20u
#define USART1_IRQn          37u
#define USART2_IRQn          38u
#define USART3_IRQn          39u

/* ======================================================================
 * SPI1, DMA1, DWT: used by the XVC (JTAG) function of the MASTER
 * ==================================================================== */
typedef struct {
    KM_REG CR1;       /* 0x00 */
    KM_REG CR2;       /* 0x04 */
    KM_REG SR;        /* 0x08 */
    KM_REG DR;        /* 0x0C */
} SPI_TypeDef;
#define SPI1 ((SPI_TypeDef *)0x40013000ul)

#define RCC_APB2ENR_SPI1EN    (1ul << 12)
#define RCC_APB2RSTR_SPI1RST  (1ul << 12)
#define RCC_AHBENR_DMA1EN     (1ul << 0)

#define SPI_CR1_CPHA      (1ul << 0)
#define SPI_CR1_CPOL      (1ul << 1)
#define SPI_CR1_MSTR      (1ul << 2)
#define SPI_CR1_BR_Pos    3u              /* fPCLK / 2^(BR+1) */
#define SPI_CR1_SPE       (1ul << 6)
#define SPI_CR1_LSBFIRST  (1ul << 7)
#define SPI_CR1_SSI       (1ul << 8)
#define SPI_CR1_SSM       (1ul << 9)
#define SPI_CR2_RXDMAEN   (1ul << 0)
#define SPI_CR2_TXDMAEN   (1ul << 1)
#define SPI_SR_TXE        (1ul << 1)
#define SPI_SR_BSY        (1ul << 7)

typedef struct {
    KM_REG CCR;
    KM_REG CNDTR;
    KM_REG CPAR;
    KM_REG CMAR;
    KM_REG RESERVED0;
} DMA_Channel_TypeDef;
typedef struct {
    KM_REG ISR;                     /* 0x00 */
    KM_REG IFCR;                    /* 0x04 */
    DMA_Channel_TypeDef CH[7];      /* 0x08, channel n at CH[n - 1] */
} DMA_TypeDef;
#define DMA1 ((DMA_TypeDef *)0x40020000ul)

#define DMA_ISR_TCIF(n)   (2ul << (4u * ((n) - 1u)))
#define DMA_ISR_TEIF(n)   (8ul << (4u * ((n) - 1u)))
#define DMA_IFCR_ALL(n)   (0xFul << (4u * ((n) - 1u)))
#define DMA_CCR_EN        (1ul << 0)
#define DMA_CCR_DIR       (1ul << 4)    /* 1 = memory to peripheral */
#define DMA_CCR_MINC      (1ul << 7)
#define DMA_CCR_PL_HIGH   (2ul << 12)

typedef struct {
    KM_REG CTRL;
    KM_REG CYCCNT;
} DWT_TypeDef;
#define DWT ((DWT_TypeDef *)0xE0001000ul)
#define DWT_CTRL_CYCCNTENA        (1ul << 0)
#define COREDEBUG_DEMCR           (*(KM_REG *)0xE000EDFCul)
#define COREDEBUG_DEMCR_TRCENA    (1ul << 24)

#endif /* KM_MCU_REGS_H */
