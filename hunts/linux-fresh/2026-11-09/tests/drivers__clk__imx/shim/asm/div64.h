/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: do_div on a 64-bit host (u64 dividend, u32 divisor, remainder back). */
#ifndef SHIM_ASM_DIV64_H
#define SHIM_ASM_DIV64_H
#include <stdint.h>
#define do_div(n, base) ({ uint32_t __b = (base); uint32_t __r = (uint32_t) ((n) % __b); \
                           (n) = (n) / __b; __r; })
#endif
