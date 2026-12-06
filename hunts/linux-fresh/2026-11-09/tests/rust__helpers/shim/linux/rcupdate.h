/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/rcupdate.h>: single-threaded tests, plain stores. */
#ifndef KSHIM_RCUPDATE_H
#define KSHIM_RCUPDATE_H
#define rcu_assign_pointer(p, v)  __atomic_store_n (&(p), (v), __ATOMIC_RELEASE)
#define RCU_INIT_POINTER(p, v)    WRITE_ONCE (p, v)
#define rcu_dereference_raw(p)    READ_ONCE (p)
#define rcu_dereference(p)        READ_ONCE (p)
#define rcu_dereference_protected(p, c) (p)
#define rcu_read_lock()           ((void) 0)
#define rcu_read_unlock()         ((void) 0)
#endif
