/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */

#include "hotkey.h"

#include "slave.h"
#include "util.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <unistd.h>

struct keyboard {
    int  fd;
    char path[280];
    int  down[8]; /* LCtrl LAlt LShift LMeta RCtrl RAlt RShift RMeta */
};

static struct keyboard g_kb[HK_MAX_KEYBOARDS];
static int             g_nkb;
static struct hk_combo   g_hk;
static int             g_noaccess_logged;

/* ---------------------------------------------------------------- parsing */

static const int letter_codes[26] = {
    KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J,
    KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T,
    KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z
};

static const int digit_codes[10] = {
    KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9
};

static const struct { const char *name; int code; } named_keys[] = {
    { "pause", KEY_PAUSE },       { "scrolllock", KEY_SCROLLLOCK },
    { "scroll", KEY_SCROLLLOCK }, { "insert", KEY_INSERT },
    { "delete", KEY_DELETE },     { "home", KEY_HOME },
    { "end", KEY_END },           { "pageup", KEY_PAGEUP },
    { "pagedown", KEY_PAGEDOWN }, { "space", KEY_SPACE },
    { "tab", KEY_TAB },           { "back", KEY_BACKSPACE },
    { "escape", KEY_ESC },        { "esc", KEY_ESC },
    { "enter", KEY_ENTER },       { "return", KEY_ENTER },
    { "left", KEY_LEFT },         { "right", KEY_RIGHT },
    { "up", KEY_UP },             { "down", KEY_DOWN },
    { "printscreen", KEY_SYSRQ },
};

static int function_key(int n)
{
    static const int lo[10] = { KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5,
                                KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10 };

    if (n >= 1 && n <= 10)
        return lo[n - 1];
    if (n == 11)
        return KEY_F11;
    if (n == 12)
        return KEY_F12;
    if (n >= 13 && n <= 24)
        return KEY_F13 + (n - 13);
    return 0;
}

/* Map a (lower-cased) key name to an evdev code, 0 if unknown. */
static int key_from_name(const char *n)
{
    size_t len = strlen(n);
    size_t i;

    if (len == 1 && n[0] >= 'a' && n[0] <= 'z')
        return letter_codes[n[0] - 'a'];
    if (len == 1 && n[0] >= '0' && n[0] <= '9')
        return digit_codes[n[0] - '0'];
    if (len == 2 && n[0] == 'd' && n[1] >= '0' && n[1] <= '9')
        return digit_codes[n[1] - '0'];
    if (n[0] == 'f' && len >= 2 && len <= 3) {
        char *end;
        long v = strtol(n + 1, &end, 10);

        if (*end == '\0' && isdigit((unsigned char)n[1]))
            return function_key((int)v);
        return 0;
    }
    for (i = 0; i < sizeof named_keys / sizeof named_keys[0]; i++)
        if (!strcmp(n, named_keys[i].name))
            return named_keys[i].code;
    return 0;
}

int hk_parse_spec(const char *text, struct hk_combo *hk)
{
    char buf[HOTKEY_TEXT_MAX + 1];
    char *save = NULL, *tok;

    hk->code = 0;
    hk->mod_mask = 0;
    snprintf(buf, sizeof buf, "%s", text);

    /* strtok_r would merge "++"; walk the string manually so an empty
     * part is an error. */
    save = buf;
    for (;;) {
        char *plus = strchr(save, '+');
        char *e;

        tok = save;
        if (plus)
            *plus = '\0';
        while (*tok && isspace((unsigned char)*tok))
            tok++;
        e = tok + strlen(tok);
        while (e > tok && isspace((unsigned char)e[-1]))
            *--e = '\0';
        for (e = tok; *e; e++)
            *e = (char)tolower((unsigned char)*e);

        if (!strcmp(tok, "ctrl") || !strcmp(tok, "control"))
            hk->mod_mask |= HK_MOD_CTRL;
        else if (!strcmp(tok, "alt"))
            hk->mod_mask |= HK_MOD_ALT;
        else if (!strcmp(tok, "shift"))
            hk->mod_mask |= HK_MOD_SHIFT;
        else if (!strcmp(tok, "win") || !strcmp(tok, "super") ||
                 !strcmp(tok, "meta"))
            hk->mod_mask |= HK_MOD_META;
        else {
            int code = key_from_name(tok);

            if (!code || hk->code) /* unknown name, or a second key */
                goto bad;
            hk->code = code;
        }
        if (!plus)
            break;
        save = plus + 1;
    }
    if (!hk->code)
        goto bad;
    return 0;
bad:
    hk->code = 0;
    hk->mod_mask = 0;
    return -1;
}

void hk_arm(const struct hk_combo *hk)
{
    g_hk = *hk;
}

/* --------------------------------------------------------------- devices */

#define BITS_LONG (8 * sizeof(unsigned long))

static int bit_set(const unsigned long *bitmap_words, int bit)
{
    return (bitmap_words[bit / BITS_LONG] >> (bit % BITS_LONG)) & 1UL;
}

static int already_open(const char *path)
{
    int i;

    for (i = 0; i < g_nkb; i++)
        if (!strcmp(g_kb[i].path, path))
            return 1;
    return 0;
}

/* Returns 1 if opened and kept, 0 if rejected, -1 if EACCES. */
static int try_keyboard(const char *path)
{
    unsigned long keys[KEY_MAX / BITS_LONG + 1];
    unsigned short dev_ids[4];          /* EVIOCGID: bus, vendor, product, version */
    char name[80];
    struct keyboard *k;
    int fd;

    fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return errno == EACCES ? -1 : 0;

    memset(keys, 0, sizeof keys);
    if (ioctl(fd, EVIOCGID, dev_ids) < 0 ||
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 ||
        !bit_set(keys, g_hk.code) || !bit_set(keys, KEY_LEFTCTRL) ||
        (dev_ids[1] == UKM_VID && dev_ids[2] == UKM_PID_SLAVE)) {
        close(fd);
        return 0;
    }
    if (ioctl(fd, EVIOCGNAME(sizeof name), name) < 0)
        snprintf(name, sizeof name, "?");

    k = &g_kb[g_nkb++];
    memset(k, 0, sizeof *k);
    k->fd = fd;
    snprintf(k->path, sizeof k->path, "%s", path);
    km_log("keyboard: %s (%s %04x:%04x)", path, name, dev_ids[1], dev_ids[2]);
    return 1;
}

void hk_rescan(void)
{
    DIR *dir;
    struct dirent *ent;
    int denied = 0, opened = 0;

    if (g_hk.code == 0 || (dir = opendir("/dev/input")) == NULL)
        return;
    for (ent = readdir(dir); ent != NULL && g_nkb < HK_MAX_KEYBOARDS; ent = readdir(dir)) {
        char node[280];
        int verdict;

        if (strncmp(ent->d_name, "event", 5) == 0) {
            snprintf(node, sizeof node, "/dev/input/%s", ent->d_name);
            if (!already_open(node)) {
                verdict = try_keyboard(node);
                denied |= (verdict < 0);
                opened += (verdict > 0);
            }
        }
    }
    closedir(dir);

    if (denied && !opened && g_nkb == 0 && !g_noaccess_logged) {
        g_noaccess_logged = 1;
        km_log("hotkey: no access to /dev/input/event* "
               "(add the user to group 'input' and log in again)");
    }
}

int hk_poll_fill(struct pollfd *pfds)
{
    int i;

    for (i = 0; i < g_nkb; i++) {
        pfds[i].fd = g_kb[i].fd;
        pfds[i].events = POLLIN;
        pfds[i].revents = 0;
    }
    return g_nkb;
}

static void close_keyboard(int idx)
{
    km_log("keyboard closed: %s", g_kb[idx].path);
    close(g_kb[idx].fd);
    memmove(&g_kb[idx], &g_kb[idx + 1],
            (size_t)(g_nkb - idx - 1) * sizeof g_kb[0]);
    g_nkb--;
}

static unsigned current_mods(const struct keyboard *k)
{
    unsigned m = 0;

    if (k->down[0] || k->down[4])
        m |= HK_MOD_CTRL;
    if (k->down[1] || k->down[5])
        m |= HK_MOD_ALT;
    if (k->down[2] || k->down[6])
        m |= HK_MOD_SHIFT;
    if (k->down[3] || k->down[7])
        m |= HK_MOD_META;
    return m;
}

static int modifier_slot(int code)
{
    switch (code) {
    case KEY_LEFTCTRL:   return 0;
    case KEY_LEFTALT:    return 1;
    case KEY_LEFTSHIFT:  return 2;
    case KEY_LEFTMETA:   return 3;
    case KEY_RIGHTCTRL:  return 4;
    case KEY_RIGHTALT:   return 5;
    case KEY_RIGHTSHIFT: return 6;
    case KEY_RIGHTMETA:  return 7;
    default:             return -1;
    }
}

/* Drain one keyboard; returns hotkey firings, or -1 on a fatal read error. */
static int drain(struct keyboard *k)
{
    struct input_event batch[32];
    int fired = 0;
    ssize_t got;

    while ((got = read(k->fd, batch, sizeof batch)) > 0) {
        const struct input_event *e = batch;
        const struct input_event *stop = batch + (size_t)got / sizeof batch[0];

        for (; e != stop; e++) {
            int slot = (e->type == EV_KEY) ? modifier_slot(e->code) : -2;

            if (slot >= 0)
                k->down[slot] = (e->value != 0);
            else if (slot == -1 && e->code == g_hk.code && e->value == 1 &&
                     current_mods(k) == g_hk.mod_mask)
                fired++;
        }
    }
    /* 0 = device gone; EAGAIN/EINTR = drained for now */
    if (got < 0 && (errno == EAGAIN || errno == EINTR))
        return fired;
    return -1;
}

int hk_poll_handle(const struct pollfd *pfds, int n)
{
    int i, fired = 0;

    /* last to first, so closing one keeps the lower indexes valid */
    for (i = n - 1; i >= 0; i--) {
        short re = pfds[i].revents;
        int r;

        if (!re || i >= g_nkb)
            continue;
        if (re & (POLLERR | POLLHUP | POLLNVAL)) {
            close_keyboard(i);
            continue;
        }
        if (re & POLLIN) {
            r = drain(&g_kb[i]);
            if (r < 0)
                close_keyboard(i);
            else
                fired += r;
        }
    }
    return fired;
}
