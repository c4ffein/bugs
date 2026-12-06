/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/spinlock_types.h>: a spinlock is a held flag, so a
** test can check who returns holding it. */
#ifndef KSHIM_SPINLOCK_TYPES_H
#define KSHIM_SPINLOCK_TYPES_H
typedef struct { int held; } spinlock_t;
typedef struct { int held; } raw_spinlock_t;
#define __SPIN_LOCK_UNLOCKED(name) { 0 }
#define DEFINE_SPINLOCK(x) spinlock_t x = { 0 }
#endif
