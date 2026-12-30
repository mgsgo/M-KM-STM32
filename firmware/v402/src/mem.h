/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * mem.h - freestanding memcpy/memset (see mem.c).
 */
#ifndef APP_MEM_H
#define APP_MEM_H

#include <stddef.h>

void *memcpy(void *dst, const void *src, size_t n);
void *memset(void *dst, int value, size_t n);

#endif /* APP_MEM_H */
