/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */

/* Global hotkey detection by passively reading evdev keyboards. */
#ifndef USBKMHOST_HOTKEY_H
#define USBKMHOST_HOTKEY_H

#include <poll.h>

#define HK_MAX_KEYBOARDS 16
#define HK_RESCAN_MS     3000

struct hk_combo {
    int      code;   /* evdev key code, 0 = invalid / none */
    unsigned mod_mask;   /* required modifier set (HK_MOD_*) */
};

#define HK_MOD_CTRL  1u
#define HK_MOD_ALT   2u
#define HK_MOD_SHIFT 4u
#define HK_MOD_META  8u

/* Parse "Ctrl+Alt+F12" style text. Returns 0 on success, -1 if invalid. */
int  hk_parse_spec(const char *text, struct hk_combo *hk);

/* Set the hotkey that hk_poll_handle() watches for. */
void hk_arm(const struct hk_combo *hk);

/* Open every not-yet-open qualifying keyboard (call every HK_RESCAN_MS). */
void hk_rescan(void);

/* Fill pfds (room for HK_MAX_KEYBOARDS) with the open keyboards. */
int  hk_poll_fill(struct pollfd *pfds);

/* Handle the result of poll() over the array from hk_poll_fill().
 * Returns how many times the hotkey fired. */
int  hk_poll_handle(const struct pollfd *pfds, int n);

#endif
