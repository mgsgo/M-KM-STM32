/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */

/* SLAVE board access: the hidraw node of its interface 2, which carries the
 * vendor feature report. */
#ifndef USBKMHOST_SLAVE_H
#define USBKMHOST_SLAVE_H

#include <stdint.h>

/* Local copies of the few protocol constants needed here
 * (spec 01 USB ids, spec 04 flag bits, spec 09 feature report layout). */
/* USB identity (include/usb_ids.h). The IDs are written once, as four hex
 * digits, and turned into both numbers and text from here, so this is the
 * only place in the Linux program that spells them. */
#define UKM_VID_DIGITS        1209
#define UKM_PID_MASTER_DIGITS 0002
#define UKM_PID_SLAVE_DIGITS  0003

#define UKM_HEX_(d)           0x##d
#define UKM_HEX(d)            UKM_HEX_(d)
#define UKM_TXT_(d)           #d
#define UKM_TXT(d)            UKM_TXT_(d)

#define UKM_VID               UKM_HEX(UKM_VID_DIGITS)
#define UKM_PID_MASTER        UKM_HEX(UKM_PID_MASTER_DIGITS)
#define UKM_PID_SLAVE         UKM_HEX(UKM_PID_SLAVE_DIGITS)
#define UKM_VID_TEXT          UKM_TXT(UKM_VID_DIGITS)
#define UKM_PID_MASTER_TEXT   UKM_TXT(UKM_PID_MASTER_DIGITS)
#define UKM_PID_SLAVE_TEXT    UKM_TXT(UKM_PID_SLAVE_DIGITS)

#define SLAVE_FEAT_ID       2     /* feature report id */
#define SLAVE_FEAT_LEN      8
#define SLAVE_CMD_BACK_PCA  0xC1  /* followed by 'P','A' */
#define SLAVE_CMD_BOOT      0xB1  /* followed by 'B','L' */

#define S_ENUMERATED        0x01
#define S_SUSPENDED         0x02
#define S_MASTER_SEEN       0x04

#define SLAVE_OPEN_OK       0
#define SLAVE_OPEN_NONE     (-1)
#define SLAVE_OPEN_NOACCESS (-2)

struct sb_dev {
    int  fd;           /* -1 when closed */
    char path[280];    /* /dev/hidrawN once opened */
};

struct sb_status {
    unsigned version;  /* major<<8 | minor */
    unsigned flags;
    unsigned leds;
    int      selected; /* PC A currently controls this PC */
};

void sb_init(struct sb_dev *s);

/* Returns SLAVE_OPEN_OK, SLAVE_OPEN_NONE or SLAVE_OPEN_NOACCESS. */
int  sb_open(struct sb_dev *s);
void sb_close(struct sb_dev *s);
int  sb_is_open(const struct sb_dev *s);

/* 0 on success, -1 on error (errno set). */
int  sb_read_state(struct sb_dev *s, struct sb_status *st);
int  sb_send_command(struct sb_dev *s, uint8_t cmd, uint8_t a, uint8_t b);

/* 1 if a MASTER board is attached to this PC's USB bus. */
int  sb_master_attached(void);

#endif
