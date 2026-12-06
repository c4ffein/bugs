/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef UR_SHIM_SPINLOCK_H
#define UR_SHIM_SPINLOCK_H
#include <linux/types.h>
typedef struct { int held; } raw_spinlock_t;
#define raw_spin_lock_init(l) ((l)->held = 0)
/* scoped_guard(raw_spinlock_irqsave, &lock) { body }: runs body once,
** tracking the lock so the harness can check it is released. */
extern int ur_lock_depth;
#define scoped_guard(kind, lockp) \
  for (int __ur_sg = ((lockp)->held++, ur_lock_depth++, 1); __ur_sg; \
       __ur_sg = ((lockp)->held--, ur_lock_depth--, 0))
#endif
