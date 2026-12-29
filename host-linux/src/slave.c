/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */

#include "slave.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* uevent line of a USB (bus 0003) HID device with the SLAVE's VID:PID */
#define HID_ID_PREFIX "HID_ID=0003:0000" UKM_VID_TEXT ":0000" UKM_PID_SLAVE_TEXT

void sb_init(struct sb_dev *s)
{
    s->fd = -1;
    s->path[0] = '\0';
}

int sb_is_open(const struct sb_dev *s)
{
    return s->fd >= 0;
}

void sb_close(struct sb_dev *s)
{
    if (s->fd >= 0)
        close(s->fd);
    s->fd = -1;
}

/* Does the sysfs uevent of hidraw node `name` carry the SLAVE's HID id? */
static int uevent_has_slave_id(const char *name)
{
    char path[320], text[256];
    FILE *fp;
    int match = 0;

    snprintf(path, sizeof path, "/sys/class/hidraw/%s/device/uevent", name);
    fp = fopen(path, "r");
    if (fp == NULL)
        return 0;
    while (!match && fgets(text, sizeof text, fp) != NULL)
        match = strncasecmp(text, HID_ID_PREFIX, sizeof HID_ID_PREFIX - 1) == 0;
    fclose(fp);
    return match;
}

/* True if the report descriptor holds the vendor usage page item
 * 06 00 FF (interface 2 of the SLAVE). */
static int rdesc_has_vendor_page(int fd)
{
    /* Same layout as the kernel's report-descriptor argument of
     * HIDIOCGRDESC: a 32-bit length followed by the descriptor bytes. */
    union {
        uint32_t len;
        unsigned char raw[4 + HID_MAX_DESCRIPTOR_SIZE];
    } desc;
    const unsigned char *bytes = desc.raw + 4;
    int total = 0;
    int at;

    if (ioctl(fd, HIDIOCGRDESCSIZE, &total) < 0 ||
        total <= 0 || total > HID_MAX_DESCRIPTOR_SIZE)
        return 0;
    memset(&desc, 0, sizeof desc);
    desc.len = (uint32_t)total;
    if (ioctl(fd, HIDIOCGRDESC, &desc) < 0)
        return 0;
    /* Usage Page (Vendor Defined 0xFF00) is the short item 06 00 FF. */
    for (at = 0; at + 2 < total; at++)
        if (bytes[at] == 0x06 && bytes[at + 1] == 0x00 && bytes[at + 2] == 0xFF)
            return 1;
    return 0;
}

int sb_open(struct sb_dev *s)
{
    DIR *dir;
    struct dirent *ent;
    int outcome = SLAVE_OPEN_NONE;

    sb_close(s);
    if ((dir = opendir("/sys/class/hidraw")) == NULL)
        return SLAVE_OPEN_NONE;

    for (ent = readdir(dir); ent != NULL && outcome != SLAVE_OPEN_OK; ent = readdir(dir)) {
        char node[280];
        int handle;

        if (strncmp(ent->d_name, "hidraw", 6) != 0 || !uevent_has_slave_id(ent->d_name))
            continue;
        snprintf(node, sizeof node, "/dev/%s", ent->d_name);
        handle = open(node, O_RDWR | O_CLOEXEC);
        if (handle < 0) {
            outcome = (errno == EACCES) ? SLAVE_OPEN_NOACCESS : outcome;
        } else if (rdesc_has_vendor_page(handle)) {
            s->fd = handle;
            snprintf(s->path, sizeof s->path, "%s", node);
            outcome = SLAVE_OPEN_OK;
        } else {
            close(handle);
        }
    }
    closedir(dir);
    return outcome;
}

int sb_read_state(struct sb_dev *s, struct sb_status *st)
{
    uint8_t rpt[SLAVE_FEAT_LEN] = { SLAVE_FEAT_ID };

    if (s->fd < 0) {
        errno = ENODEV;
        return -1;
    }
    if (ioctl(s->fd, HIDIOCGFEATURE(SLAVE_FEAT_LEN), rpt) < 0)
        return -1;
    /* layout (spec 09): id, version lo, version hi, flags, LEDs, selected */
    *st = (struct sb_status){
        .version  = (unsigned)(rpt[2] << 8 | rpt[1]),
        .flags    = rpt[3],
        .leds     = rpt[4],
        .selected = (rpt[5] != 0),
    };
    return 0;
}

int sb_send_command(struct sb_dev *s, uint8_t cmd, uint8_t a, uint8_t b)
{
    uint8_t rpt[SLAVE_FEAT_LEN] = { SLAVE_FEAT_ID, cmd, a, b };

    if (s->fd < 0) {
        errno = ENODEV;
        return -1;
    }
    return ioctl(s->fd, HIDIOCSFEATURE(SLAVE_FEAT_LEN), rpt) < 0 ? -1 : 0;
}

/* Read a short sysfs attribute and test whether it starts with `want`. */
static int attr_starts(const char *dir, const char *attr, const char *want)
{
    char file[320], first[32];
    FILE *fp;
    int same;

    snprintf(file, sizeof file, "/sys/bus/usb/devices/%s/%s", dir, attr);
    if ((fp = fopen(file, "r")) == NULL)
        return 0;
    same = fgets(first, sizeof first, fp) != NULL &&
           strncasecmp(first, want, strlen(want)) == 0;
    fclose(fp);
    return same;
}

int sb_master_attached(void)
{
    DIR *dir = opendir("/sys/bus/usb/devices");
    struct dirent *ent;
    int attached = 0;

    if (dir == NULL)
        return 0;
    for (ent = readdir(dir); ent != NULL && !attached; ent = readdir(dir)) {
        if (ent->d_name[0] != '.' &&
            attr_starts(ent->d_name, "idVendor", UKM_VID_TEXT) &&
            attr_starts(ent->d_name, "idProduct", UKM_PID_MASTER_TEXT))
            attached = 1;
    }
    closedir(dir);
    return attached;
}
