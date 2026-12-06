/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/mutex.h>: a held flag, as the spinlock stand-in. */
#ifndef KSHIM_MUTEX_H
#define KSHIM_MUTEX_H
#include <linux/spinlock.h>
struct mutex { int held; };
#define mutex_init(m)    ((m)->held = 0)
#define mutex_lock(m)    kshim_lock (&(m)->held, "mutex_lock on a held mutex (deadlock)")
#define mutex_unlock(m)  kshim_unlock (&(m)->held, "mutex_unlock of a free mutex")
#define mutex_trylock(m) ((m)->held ? 0 : ((m)->held = 1))
#define mutex_is_locked(m) ((m)->held)
#endif
