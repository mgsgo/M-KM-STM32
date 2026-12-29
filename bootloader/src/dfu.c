/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * dfu.c - DFU 1.1 state machine for the application flash area.
 *
 * Download: blocks are placed back to back from KM_APP_BASE (the block number
 * in wValue is not used). Each block is erased/programmed/verified during its
 * own control transfer, before the status stage, so dfuDNBUSY is never
 * reported. Bytes 0..7 of a download (stack pointer word and reset vector)
 * stay in RAM until the manifestation phase. Until then the vector words in
 * flash read as erased, so a download that stops half way leaves no image
 * that the boot-time validity test would accept.
 *
 * Upload: reads straight from flash, KM_APP_BASE up to the area end.
 */
#include "dfu.h"
#include "usbd.h"
#include "flash.h"
#include "flash_layout.h"
#include "usb_ids.h"

#define DFU_REQ_DETACH     0u
#define DFU_REQ_DNLOAD     1u
#define DFU_REQ_UPLOAD     2u
#define DFU_REQ_GETSTATUS  3u
#define DFU_REQ_CLRSTATUS  4u
#define DFU_REQ_GETSTATE   5u
#define DFU_REQ_ABORT      6u

#define REQTYPE_CLASS_OUT_IF 0x21u
#define REQTYPE_CLASS_IN_IF  0xA1u

#define HEAD_BYTES 8u

static uint8_t  cur_state;
static uint8_t  cur_status;
static uint8_t  reset_wanted;

static uint32_t dl_offset;          /* bytes accepted in this download */
static uint32_t erased_below;       /* erase frontier (absolute address) */
static uint8_t  head_saved;         /* head[] waits for manifestation */
static uint8_t  head[HEAD_BYTES];
static uint32_t ul_offset;

static uint8_t  block_buf[KM_DFU_TRANSFER_SIZE];
static uint8_t  reply[6];

void dfu_init(void)
{
    cur_state = DFU_STATE_IDLE;
    cur_status = DFU_STATUS_OK;
}

uint8_t dfu_current_state(void)
{
    return cur_state;
}

int dfu_take_reset_request(void)
{
    int r = reset_wanted;
    reset_wanted = 0u;
    return r;
}

/* Enter dfuERROR with `code` and stall the current control transfer. */
static void fail(uint8_t code)
{
    cur_state = DFU_STATE_ERROR;
    cur_status = code;
    ctl_stall();
}

void dfu_on_bus_reset(void)
{
    if (cur_state != DFU_STATE_ERROR) {      /* dfuERROR survives a bus reset */
        cur_state = DFU_STATE_IDLE;
        cur_status = DFU_STATUS_OK;
    }
}

/* Called with the complete data stage of a DNLOAD (len > 0). */
void dfu_on_data_out(const uint8_t *data, uint16_t len)
{
    uint32_t addr = KM_APP_BASE + dl_offset;
    uint32_t page;
    const uint8_t *src = data;
    uint32_t prog_addr = addr;
    uint32_t prog_len = len;
    fl_result_t res;

    /* An odd start address can only follow an odd-sized earlier block;
     * flash cannot be programmed there (see docs/spec/_gaps.md). */
    if ((addr & 1u) != 0u || addr + len > fl_app_end()) {
        fail(DFU_STATUS_ERR_ADDRESS);
        return;
    }

    fl_unlock();
    for (page = addr & ~(KM_FLASH_PAGE_SIZE - 1u); page < addr + len;
         page += KM_FLASH_PAGE_SIZE) {
        if (page < erased_below)
            continue;
        if (fl_erase_page(page) != FL_OK) {
            fl_lock();
            fail(DFU_STATUS_ERR_ERASE);
            return;
        }
        erased_below = page + KM_FLASH_PAGE_SIZE;
    }

    if (dl_offset == 0u && len >= HEAD_BYTES) {
        for (unsigned i = 0u; i < HEAD_BYTES; i++)
            head[i] = data[i];
        head_saved = 1u;
        src += HEAD_BYTES;
        prog_addr += HEAD_BYTES;
        prog_len -= HEAD_BYTES;
    }

    res = fl_program(prog_addr, src, prog_len);
    fl_lock();
    if (res == FL_ERR_PROG) {
        fail(DFU_STATUS_ERR_PROG);
        return;
    }
    if (res == FL_ERR_VERIFY) {
        fail(DFU_STATUS_ERR_VERIFY);
        return;
    }

    dl_offset += len;
    cur_state = DFU_STATE_DNLOAD_SYNC;
    ctl_ack();
}

static void req_dnload(const usb_setup_t *req)
{
    if (req->bmRequestType != REQTYPE_CLASS_OUT_IF) {
        ctl_stall();
        return;
    }
    if (req->wLength == 0u) {
        if (cur_state == DFU_STATE_DNLOAD_IDLE) {
            cur_state = DFU_STATE_MANIFEST_SYNC;
            ctl_ack();
        } else {
            fail(DFU_STATUS_ERR_NOTDONE);
        }
        return;
    }
    if ((cur_state != DFU_STATE_IDLE && cur_state != DFU_STATE_DNLOAD_IDLE) ||
        req->wLength > KM_DFU_TRANSFER_SIZE) {
        fail(DFU_STATUS_ERR_STALLEDPKT);
        return;
    }
    if (cur_state == DFU_STATE_IDLE) {          /* a new download starts */
        dl_offset = 0u;
        erased_below = KM_APP_BASE;
        head_saved = 0u;
    }
    ctl_receive(block_buf, req->wLength);
}

static void req_upload(const usb_setup_t *req)
{
    uint32_t want, avail, base, end;

    if (req->bmRequestType != REQTYPE_CLASS_IN_IF) {
        ctl_stall();
        return;
    }
    if (cur_state == DFU_STATE_IDLE) {
        ul_offset = 0u;
    } else if (cur_state != DFU_STATE_UPLOAD_IDLE) {
        fail(DFU_STATUS_ERR_STALLEDPKT);
        return;
    }

    want = (req->wLength < KM_DFU_TRANSFER_SIZE) ? req->wLength : KM_DFU_TRANSFER_SIZE;
    base = KM_APP_BASE + ul_offset;
    end = fl_app_end();
    avail = (base < end) ? end - base : 0u;
    if (avail > want)
        avail = want;

    ul_offset += avail;
    cur_state = (avail < want) ? DFU_STATE_IDLE : DFU_STATE_UPLOAD_IDLE;
    ctl_send((const void *)base, (uint16_t)avail);
}

/* Finish manifestation inside GETSTATUS: write the held-back first bytes. */
static void manifest(void)
{
    if (head_saved) {
        fl_result_t res;

        fl_unlock();
        res = fl_program(KM_APP_BASE, head, HEAD_BYTES);
        fl_lock();
        head_saved = 0u;
        if (res != FL_OK) {
            cur_state = DFU_STATE_ERROR;
            cur_status = DFU_STATUS_ERR_PROG;   /* verify errors included */
            return;
        }
    }
    cur_state = DFU_STATE_IDLE;
    reset_wanted = 1u;
}

static void req_getstatus(void)
{
    if (cur_state == DFU_STATE_DNLOAD_SYNC)
        cur_state = DFU_STATE_DNLOAD_IDLE;
    else if (cur_state == DFU_STATE_MANIFEST_SYNC)
        manifest();

    reply[0] = cur_status;
    reply[1] = (uint8_t)KM_DFU_POLL_TIMEOUT_MS;   /* bwPollTimeout, 24-bit LE */
    reply[2] = 0u;
    reply[3] = 0u;
    reply[4] = cur_state;
    reply[5] = 0u;                                /* iString */
    ctl_send(reply, 6u);
}

void dfu_on_class_request(const usb_setup_t *req)
{
    if ((req->wIndex & 0xFFu) != 0u) {
        ctl_stall();
        return;
    }

    switch (req->bRequest) {
    case DFU_REQ_DETACH:
        ctl_ack();
        reset_wanted = 1u;
        break;
    case DFU_REQ_DNLOAD:
        req_dnload(req);
        break;
    case DFU_REQ_UPLOAD:
        req_upload(req);
        break;
    case DFU_REQ_GETSTATUS:
        req_getstatus();
        break;
    case DFU_REQ_CLRSTATUS:
        if (cur_state == DFU_STATE_ERROR) {
            cur_state = DFU_STATE_IDLE;
            cur_status = DFU_STATUS_OK;
        }
        ctl_ack();
        break;
    case DFU_REQ_GETSTATE:
        reply[0] = cur_state;
        ctl_send(reply, 1u);
        break;
    case DFU_REQ_ABORT:
        cur_state = DFU_STATE_IDLE;
        cur_status = DFU_STATUS_OK;
        head_saved = 0u;
        ctl_ack();
        break;
    default:
        ctl_stall();
        break;
    }
}
