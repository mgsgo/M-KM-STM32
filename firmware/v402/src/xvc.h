/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/* XVC (JTAG) function. Origin: written for this project and its companion
 * STM32F103 JTAG adapter project; no third-party code. See THIRD_PARTY.md. */
/*
 * XVC function module: JTAG adapter as one vendor USB interface
 * (bulk OUT 0x03 + bulk IN 0x84). Public API for the USB stack that hosts it:
 * master.c.
 *
 * Needs from the host firmware: ms_now() (clock.h), GPIOA/GPIOB clocks on, everything called from one context (main loop, no ISR).
 *
 * Wire protocol (little endian). Every frame starts in a new USB packet, one
 * request at a time, one reply per request:
 *   request  58 cmd  seq16  len16  00 00       + len payload bytes
 *   reply    59 cmd  seq16  len16  status 00   + len payload bytes (0 on error)
 * SHIFT follows XVC 1.0: for each bit set TMS/TDI, sample TDO just before TCK
 * rises, pulse TCK. Vectors are LSB first; unused bits of the last reply byte = 0.
 */
#ifndef XVC_H
#define XVC_H

#include <stdint.h>

#define XVC_PROTO_VERSION   1u
#define XVC_REQ_MAGIC       0x58u
#define XVC_REPLY_MAGIC     0x59u
#define XVC_HDR_LEN         8u

/* Commands: request payload -> reply payload */
#define XVC_CMD_INFO        0x01u   /* - -> u16 proto, u16 fw, u16 max_vec, u16 core MHz,
                                       u32 tck_ns, u8 enabled, u8[3] 0 */
#define XVC_CMD_SETTCK      0x02u   /* u32 period ns -> u32 real period ns (never shorter,
                                       except at the 9 MHz .. 1 kHz limits) */
#define XVC_CMD_SHIFT       0x03u   /* u32 nbits, TMS[n], TDI[n] -> TDO[n], n = (nbits + 7) / 8 */
#define XVC_CMD_ENABLE      0x04u   /* u8 0/1 -> u8 state */
#define XVC_CMD_BOOTLOADER  0x05u   /* u32 XVC_BOOT_KEY -> - */
#define XVC_BOOT_KEY        0x544F4F42u /* "BOOT" */

/* Status */
#define XVC_OK              0u
#define XVC_ERR_FRAME       1u      /* no valid header; cmd/seq of the reply are 0 */
#define XVC_ERR_CMD         2u
#define XVC_ERR_LEN         3u      /* payload length does not fit the command */
#define XVC_ERR_DISABLED    4u      /* SHIFT without ENABLE(1) */
#define XVC_ERR_PARAM       5u      /* nbits 0 or too large, wrong boot key, enable > 1 */

/* Largest TMS / TDI / TDO vector of one SHIFT. RAM use is 2 x this + about 100. */
#ifndef XVC_MAX_VEC
#define XVC_MAX_VEC         2048u
#endif

/* ---- life cycle ---------------------------------------------------------- */

/* Once at start. Leaves every pin, SPI1 and DMA1 alone, except that PB1 is made a
 * floating input (it is wired to TDO). The function starts disabled. */
void xvc_init(uint32_t hclk);

/* JTAG pins on / off. on: PA4 TMS, PA5 TCK, PA7 TDI driven, PA6 TDO input, SPI1 and
 * DMA1 channels 2/3 in use. off: PA4..PA7 and PB0 floating, SPI1 and both channels
 * reset. No effect when already in that state. */
void xvc_enable(int on);
int  xvc_is_enabled(void);

/* Call in every main loop pass. One work unit: normally < 0.5 ms, at most about
 * 1 ms (one TCK period at the 1 kHz limit). */
void xvc_poll(void);

/* 1 = a SHIFT ran within the last 100 ms (for an LED). */
int  xvc_active(void);

/* 1 once a BOOTLOADER request was answered and 20 ms passed: the caller does its own
 * clean-up, then bl_request_entry_and_reset(). */
int  xvc_bl_requested(void);

/* ---- USB stack hooks (usb_core.h engine) --------------------------------- */

#define XVC_ITF_NUM         1u      /* interface number in the MASTER configuration */
#define XVC_EP_OUT          3u      /* endpoint address 0x03 */
#define XVC_EP_IN           4u      /* endpoint address 0x84 */
#define XVC_EP_SIZE         64u
#define XVC_PMA_RX_OFF      0x140u  /* packet memory 0x140..0x1BF */
#define XVC_PMA_TX_OFF      0x180u

void xvc_usb_reset(void);                    /* bus reset: buffer table, function off */
void xvc_usb_configure(int configured);      /* SET_CONFIGURATION */
int  xvc_usb_ep_event(unsigned ep, uint32_t ep_reg);  /* 0 = not ours */
int  xvc_usb_clear_halt(unsigned ep);        /* 0 = not ours */

#endif /* XVC_H */
