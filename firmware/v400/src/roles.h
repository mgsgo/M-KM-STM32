/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * roles.h - entry points of the two application roles. Neither returns.
 */
#ifndef APP_ROLES_H
#define APP_ROLES_H

void master_run(void) __attribute__((noreturn));
void slave_run(void) __attribute__((noreturn));

#endif /* APP_ROLES_H */
