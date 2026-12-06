/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/atomic.h>: the int atomic_t operations refcount.h
** uses, on GCC __atomic builtins (two's-complement wrap, as the kernel). */
#ifndef KSHIM_ATOMIC_H
#define KSHIM_ATOMIC_H

typedef struct { int counter; } atomic_t;
#define ATOMIC_INIT(i) { (i) }

static inline __attribute__ ((unused)) int atomic_read (const atomic_t * v)
{ return __atomic_load_n (&v->counter, __ATOMIC_RELAXED); }
static inline __attribute__ ((unused)) void atomic_set (atomic_t * v, int i)
{ __atomic_store_n (&v->counter, i, __ATOMIC_RELAXED); }
static inline __attribute__ ((unused)) void atomic_set_release (atomic_t * v, int i)
{ __atomic_store_n (&v->counter, i, __ATOMIC_RELEASE); }

#define KSHIM_TRY_CMPXCHG(sfx, mo) \
  static inline __attribute__ ((unused)) bool \
  atomic_try_cmpxchg##sfx (atomic_t * v, int * old, int nw) \
  { return __atomic_compare_exchange_n (&v->counter, old, nw, false, mo, __ATOMIC_RELAXED); }
KSHIM_TRY_CMPXCHG (, __ATOMIC_SEQ_CST)
KSHIM_TRY_CMPXCHG (_relaxed, __ATOMIC_RELAXED)
KSHIM_TRY_CMPXCHG (_acquire, __ATOMIC_ACQUIRE)
KSHIM_TRY_CMPXCHG (_release, __ATOMIC_RELEASE)

#define KSHIM_FETCH(op, sfx, mo) \
  static inline __attribute__ ((unused)) int atomic_fetch_##op##sfx (int i, atomic_t * v) \
  { return __atomic_fetch_##op (&v->counter, i, mo); }
KSHIM_FETCH (add, , __ATOMIC_SEQ_CST)
KSHIM_FETCH (add, _relaxed, __ATOMIC_RELAXED)
KSHIM_FETCH (add, _acquire, __ATOMIC_ACQUIRE)
KSHIM_FETCH (add, _release, __ATOMIC_RELEASE)
KSHIM_FETCH (sub, , __ATOMIC_SEQ_CST)
KSHIM_FETCH (sub, _relaxed, __ATOMIC_RELAXED)
KSHIM_FETCH (sub, _acquire, __ATOMIC_ACQUIRE)
KSHIM_FETCH (sub, _release, __ATOMIC_RELEASE)

static inline __attribute__ ((unused)) void atomic_inc (atomic_t * v)
{ (void) atomic_fetch_add (1, v); }
static inline __attribute__ ((unused)) void atomic_dec (atomic_t * v)
{ (void) atomic_fetch_sub (1, v); }

#endif
