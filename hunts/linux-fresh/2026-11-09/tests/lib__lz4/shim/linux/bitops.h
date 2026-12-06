/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/bitops.h>: __ffs / __fls on unsigned long (64-bit). */
#ifndef SHIM_LINUX_BITOPS_H
#define SHIM_LINUX_BITOPS_H
#define BITS_PER_LONG 64
static inline unsigned long __ffs (unsigned long w) { return (unsigned long) __builtin_ctzl (w); }
static inline unsigned long __fls (unsigned long w) { return 63UL - (unsigned long) __builtin_clzl (w); }
#endif
