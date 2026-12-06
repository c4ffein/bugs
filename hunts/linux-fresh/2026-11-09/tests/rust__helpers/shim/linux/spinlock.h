/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/spinlock.h>: single-threaded; locking a held lock or
** unlocking a free one is a test failure (it would deadlock / corrupt). */
#ifndef KSHIM_SPINLOCK_H
#define KSHIM_SPINLOCK_H
#include <linux/spinlock_types.h>
static inline __attribute__ ((unused)) void kshim_lock (int * held, const char * what)
{ if (*held) hegel_fail (what); *held = 1; }
static inline __attribute__ ((unused)) void kshim_unlock (int * held, const char * what)
{ if (!*held) hegel_fail (what); *held = 0; }
#define spin_lock_init(l)    ((l)->held = 0)
#define spin_lock(l)         kshim_lock (&(l)->held, "spin_lock on a held lock (deadlock)")
#define spin_unlock(l)       kshim_unlock (&(l)->held, "spin_unlock of a free lock")
#define spin_trylock(l)      ((l)->held ? 0 : ((l)->held = 1))
#define spin_lock_irqsave(l, f)      do { (f) = 0x5a; spin_lock (l); } while (0)
#define spin_unlock_irqrestore(l, f) do { (void) (f); spin_unlock (l); } while (0)
#define spin_lock_irq(l)     spin_lock (l)
#define spin_unlock_irq(l)   spin_unlock (l)
#define spin_lock_bh(l)      spin_lock (l)
#define spin_unlock_bh(l)    spin_unlock (l)
#define raw_spin_lock_init(l) ((l)->held = 0)
#define raw_spin_lock(l)     spin_lock (l)
#define raw_spin_unlock(l)   spin_unlock (l)
#define raw_spin_trylock(l)  spin_trylock (l)
#define raw_spin_lock_irqsave(l, f)      spin_lock_irqsave (l, f)
#define raw_spin_unlock_irqrestore(l, f) spin_unlock_irqrestore (l, f)
#define raw_spin_trylock_irqsave(l, f)   ({ (f) = 0x5a; spin_trylock (l); })
#define lockdep_assert_held(l) ((void) 0)
#endif
