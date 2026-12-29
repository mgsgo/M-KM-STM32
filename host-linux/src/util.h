/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */

/* Small helpers shared by the usbkmhost modules: logging, clock, settings
 * file, desktop notifications and file locations. */
#ifndef USBKMHOST_UTIL_H
#define USBKMHOST_UTIL_H

#include <stdint.h>
#include <stddef.h>

#define USBKMHOST_VERSION "1.00"

#define HOTKEY_TEXT_MAX 64

struct km_config {
    char hotkey[HOTKEY_TEXT_MAX]; /* empty = no hotkey */
    int  notify;                  /* non-zero = desktop notifications */
};

/* Absolute path of the settings directory D (see spec 09 section 2). */
void km_config_dir(char *out, size_t cap);

/* Fill cfg with defaults, then overlay the settings file if readable. */
void km_config_load(const char *ini_path, struct km_config *cfg);

/* Monotonic clock in milliseconds. */
uint64_t km_now_ms(void);

/* Diagnostic log. km_log_open() rolls an oversized file over and opens it.
 * Lines go to stderr as well unless echo_stderr is 0. Before the log is
 * opened, lines only go to stderr (when echo is on). */
void km_log_open(const char *dir, int echo_stderr);
void km_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void km_log_close(void);

/* Log "notify: title - body" and, if enabled and a display is available,
 * spawn notify-send without waiting for it. */
void km_notify(int enabled, const char *title, const char *body);

#endif
