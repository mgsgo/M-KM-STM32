/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * main.c - bootloader entry: boot decision, then the DFU-mode main loop.
 *
 * DFU-mode start-up order (spec 03 section 1): clocks, GPIO/LED, SysTick,
 * forced D+ detach, serial selection, USB init. The loop is fully polled:
 * one 1 ms tick (SysTick COUNTFLAG) drives the LED and the delayed reset,
 * then the USB device is serviced.
 */
#include <stdint.h>
#include "boot.h"
#include "board_pins.h"
#include "desc.h"
#include "dfu.h"
#include "hw.h"
#include "mcu_regs.h"
#include "serial.h"
#include "usbd.h"

void bl_main(void);

/* Final detach and reset (spec 03 section 8). */
static __attribute__((noreturn)) void detach_and_reset(void)
{
    USB->CNTR = USB_CNTR_FRES | USB_CNTR_PDWN;
    hw_usb_dp_pulse();
    hw_system_reset();
}

void bl_main(void)
{
    uint32_t serial[3];
    uint32_t core_hz;
    uint32_t led_ms = 0u;
    uint32_t reset_in_ms = 0u;      /* 0 = no reset scheduled */
    int reset_requested = 0;

    if (!boot_dfu_requested() && boot_app_valid())
        boot_start_app();

    core_hz = hw_clock_init();
    hw_gpio_init();
    hw_tick_init(core_hz);
    hw_usb_dp_pulse();

    serial_select(serial);
    desc_set_serial(serial);

    dfu_init();
    ctl_engine_start();

    for (;;) {
        if (dfu_take_reset_request())
            reset_requested = 1;

        if (hw_tick_elapsed()) {
            uint32_t half = (dfu_current_state() == DFU_STATE_IDLE) ?
                            KM_DFU_LED_IDLE_HALF_MS : KM_DFU_LED_BUSY_HALF_MS;

            if (++led_ms >= half) {
                led_ms = 0u;
                hw_led_toggle();
            }

            if (reset_requested && reset_in_ms == 0u) {
                reset_in_ms = KM_DFU_RESET_DELAY_MS;   /* armed on this tick */
            } else if (reset_in_ms != 0u && --reset_in_ms == 0u) {
                detach_and_reset();
            }
        }

        ctl_engine_service();
    }
}
