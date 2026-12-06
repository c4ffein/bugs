/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_MATH64_H
#define SHIM_LINUX_MATH64_H
#include <linux/types.h>
#include <asm/div64.h>
static inline u64 div64_u64 (u64 dividend, u64 divisor) { return dividend / divisor; }
static inline u64 div_u64 (u64 dividend, u32 divisor) { return dividend / divisor; }
static inline s64 div_s64 (s64 dividend, s32 divisor) { return dividend / divisor; }
static inline u64 div64_ul (u64 dividend, unsigned long divisor) { return dividend / divisor; }
#endif
