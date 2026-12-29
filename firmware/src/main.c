/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * main.c - common start-up of both roles (docs/spec/05 section 1):
 * clocks, SysTick, GPIO/LED, role strap on PB8, D+ pulse, then the role
 * main loop, which never returns.
 */
#include "clock.h"
#include "board.h"
#include "roles.h"

int main(void)
{
    int is_master;

    clk_setup_pll();
    systick_init();
    board_gpio_init();

    is_master = board_role_is_master();   /* read once; change needs a reset */

    board_usb_dp_pulse();

    if (is_master)
        master_run();
    slave_run();
}
