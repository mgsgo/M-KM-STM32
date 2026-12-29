/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * boot.h - reset-time decision between the application and DFU mode
 * (spec 02 sections 3 to 5). Runs on the reset clock (HSI 8 MHz).
 */
#ifndef BL_BOOT_H
#define BL_BOOT_H

/* Returns 1 if the bootloader must stay in DFU mode. Consumes the backup
 * register markers and the reset flags. */
int boot_dfu_requested(void);

/* Returns 1 if the image at the application base passes the validity test. */
int boot_app_valid(void);

/* Opens the double-tap window, relocates VTOR and jumps; never returns. */
__attribute__((noreturn)) void boot_start_app(void);

#endif /* BL_BOOT_H */
