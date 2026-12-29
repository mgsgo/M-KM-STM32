/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */

#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define LOG_ROLL_BYTES 524288L

static FILE *g_logf;
static int   g_echo; /* off until km_log_open() asks for it */

void km_config_dir(char *out, size_t cap)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");

    if (xdg && *xdg)
        snprintf(out, cap, "%s/usbkmhost", xdg);
    else if (home && *home)
        snprintf(out, cap, "%s/.config/usbkmhost", home);
    else
        snprintf(out, cap, "/tmp/.config/usbkmhost");
}

/* Drop leading and trailing white space in place; returns the new start. */
static char *str_strip(char *text)
{
    size_t len;

    text += strspn(text, " \t\r\n\v\f");
    len = strlen(text);
    while (len > 0 && isspace((unsigned char)text[len - 1]))
        len--;
    text[len] = '\0';
    return text;
}

void km_config_load(const char *ini_path, struct km_config *cfg)
{
    FILE *fp;
    char entry[256];

    snprintf(cfg->hotkey, sizeof cfg->hotkey, "Ctrl+Alt+F12");
    cfg->notify = 1;

    if ((fp = fopen(ini_path, "r")) == NULL)
        return;
    while (fgets(entry, sizeof entry, fp) != NULL) {
        char *sep = strchr(entry, '=');
        const char *name, *value;

        /* comment lines start with '#' or ';'; lines without '=' are ignored */
        if (entry[0] == '#' || entry[0] == ';' || sep == NULL)
            continue;
        sep[0] = '\0';
        name = str_strip(entry);
        value = str_strip(sep + 1);
        if (strcasecmp(name, "Hotkey") == 0)
            snprintf(cfg->hotkey, sizeof cfg->hotkey, "%s", value);
        else if (strcasecmp(name, "Notify") == 0)
            cfg->notify = (atoi(value) != 0);
    }
    fclose(fp);
}

uint64_t km_now_ms(void)
{
    struct timespec mono;
    uint64_t ms;

    clock_gettime(CLOCK_MONOTONIC, &mono);
    ms = (uint64_t)mono.tv_nsec / 1000000u;
    return ms + 1000u * (uint64_t)mono.tv_sec;
}

void km_log_open(const char *dir, int echo_stderr)
{
    char logfile[512], rolled[520];
    struct stat info;

    g_echo = echo_stderr;
    snprintf(logfile, sizeof logfile, "%s/usbkmhost-diag.log", dir);
    snprintf(rolled, sizeof rolled, "%s.old", logfile);
    /* keep at most one previous file once the log is past 512 KiB */
    if (stat(logfile, &info) == 0 && info.st_size > LOG_ROLL_BYTES)
        rename(logfile, rolled);
    g_logf = fopen(logfile, "a");
}

void km_log_close(void)
{
    if (g_logf)
        fclose(g_logf);
    g_logf = NULL;
}

void km_log(const char *fmt, ...)
{
    char msg[512], stamp[32];
    time_t t = time(NULL);
    struct tm tmv;
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    localtime_r(&t, &tmv);
    strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &tmv);
    if (g_logf) {
        fprintf(g_logf, "%s %s\n", stamp, msg);
        fflush(g_logf);
    }
    if (g_echo) {
        fprintf(stderr, "%s %s\n", stamp, msg);
        fflush(stderr);
    }
}

void km_notify(int enabled, const char *title, const char *body)
{
    const char *d, *w;
    pid_t pid;

    km_log("notify: %s - %s", title, body);
    if (!enabled)
        return;
    d = getenv("DISPLAY");
    w = getenv("WAYLAND_DISPLAY");
    if ((!d || !*d) && (!w || !*w))
        return;

    pid = fork();
    if (pid != 0)
        return;               /* parent (or fork failure): never waits */
    {
        int sink = open("/dev/null", O_RDWR);
        static const char tool[] = "notify-send";

        if (sink >= 0) {
            dup2(sink, STDOUT_FILENO);
            dup2(sink, STDERR_FILENO);
        }
        execlp(tool, tool, "-a", "UsbKmHost", "-t", "2500", title, body, (char *)NULL);
        _exit(127);
    }
    /* the parent never waits; the daemon ignores SIGCHLD */
}
