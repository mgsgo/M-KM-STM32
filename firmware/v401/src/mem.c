/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 mgsgo */
/*
 * mem.c - the two C library routines the compiler may emit calls to on its
 * own (structure copies and clears). The image links with -nostdlib and
 * without libgcc, so they are provided here.
 *
 * Built with -fno-builtin -fno-tree-loop-distribute-patterns so that these
 * loops are not turned back into calls to themselves.
 */
#include <stdint.h>
#include <stddef.h>

#include "mem.h"

void *memcpy(void *dst, const void *src, size_t n)
{
    size_t k;

    for (k = 0; k < n; k++)
        ((uint8_t *)dst)[k] = ((const uint8_t *)src)[k];
    return dst;
}

void *memset(void *dst, int value, size_t n)
{
    size_t k;

    for (k = 0; k < n; k++)
        ((uint8_t *)dst)[k] = (uint8_t)value;
    return dst;
}
