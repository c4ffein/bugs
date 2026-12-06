/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_SPINLOCK_TYPES_H
#define SHIM_LINUX_SPINLOCK_TYPES_H
#include "types.h"
typedef struct { int unused; } spinlock_t;
#define DEFINE_SPINLOCK(x) spinlock_t x = { 0 }
#define spin_lock_irqsave(l, f) do { (void) (l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (void) (l); (void) (f); } while (0)
#endif
