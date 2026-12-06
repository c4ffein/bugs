/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Userspace stand-ins for the generic kernel services fs/afs/addr_list.c
** uses: allocation, refcounts, RCU callbacks, debug printing, ctype.  Each
** keeps the behaviour the code relies on and adds what a test needs to see:
**
**   kzalloc_flex / kfree   calloc / free of EXACTLY the requested size (so
**                          ASan sees a one-element overrun of addrs[]), a
**                          count of live blocks, and "the Nth allocation
**                          fails" for error-path tests.
**   refcount_t             a plain counter; an increment from zero or a
**                          decrement below one is a failure, as the kernel's
**                          refcount_warn_saturate() would WARN.
**   call_rcu               DEFERRED, like the real one: callbacks are queued
**                          and run by shim_rcu_drain(), which a test calls
**                          where a grace period may elapse.  Running them
**                          inside call_rcu() would hide a use after the put.
**
** Types come from the kernel's own userspace headers (tools/include):
** linux/types.h, linux/compiler.h, linux/err.h, linux/container_of.h.
*/
#ifndef AFS_SHIM_BASE_H
#define AFS_SHIM_BASE_H

/* First: tools/include/linux/compiler.h defines `noinline`, `__packed`,
** `fallthrough`... as macros, which must not reach hegel_c.h or libc. */
#include "hegel_c.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <linux/compiler.h>
#include <linux/types.h>
#include <linux/err.h>
#include <linux/container_of.h>

/* `noinline` is a macro by now (see above): spell attributes with
** underscores.  noipa keeps GCC from reasoning across the call. */
#if defined (__GNUC__) && !defined (__clang__) && __GNUC__ >= 8
#define SHIM_NOINLINE __attribute__ ((__noinline__, __noclone__, __noipa__))
#else
#define SHIM_NOINLINE __attribute__ ((__noinline__))
#endif

/* ---- annotations and exports: nothing in userspace ---- */

#ifndef __rcu
#define __rcu
#endif
#ifndef __counted_by
#define __counted_by(member)
#endif
#ifndef EXPORT_SYMBOL
#define EXPORT_SYMBOL(sym)
#endif

/* ---- allocation ---- */

static long         shim_alloc_calls;         /* allocations asked for since shim_reset () */
static long         shim_alloc_fail_at = -1;  /* the one (0-based) that returns NULL; -1: none */
static long         shim_live;                /* blocks allocated and not freed yet */

static void *
shim_alloc (size_t size, int zero)
{
  void *              p;

  if (shim_alloc_calls ++ == shim_alloc_fail_at)
    return (NULL);
  p = zero ? calloc (1, size) : malloc (size);
  if (p == NULL)
    hegel_health_fail ("shim: the host is out of memory");
  shim_live ++;
  return (p);
}

static inline void *
kmalloc (size_t size, gfp_t gfp)
{
  return (shim_alloc (size, 0));
}

static inline void *
kzalloc (size_t size, gfp_t gfp)
{
  return (shim_alloc (size, 1));
}

static inline void
kfree (const void * p)
{
  if (p != NULL) {
    shim_live --;
    free ((void *) p);
  }
}

/* include/linux/slab.h:1159, kzalloc_flex (P, FAM, COUNT[, gfp]): a zeroed
** struct with COUNT trailing FAM elements, sizeof (struct) + COUNT elements
** as struct_size_t() computes it.  (With a compiler that has
** __builtin_counted_by_ref the kernel also stores COUNT in the counter; GCC
** before 15 does not, and addr_list.c sets max_addrs itself.) */
#define kzalloc_flex(P, FAM, COUNT, ...) \
  ((typeof (P) *) shim_alloc (sizeof (typeof (P)) + \
                              (size_t) (COUNT) * sizeof (((typeof (P) *) 0)->FAM[0]), 1))

/* ---- refcounts ---- */

typedef struct {
  int                 refs;
} refcount_t;

static inline void
refcount_set (refcount_t * r, int n)
{
  r->refs = n;
}

static inline unsigned int
refcount_read (const refcount_t * r)
{
  return ((unsigned int) r->refs);
}

static inline void
__refcount_inc (refcount_t * r, int * oldp)
{
  int                 old = r->refs;

  if (oldp != NULL)
    *oldp = old;
  if (old <= 0)
    hegel_fail ("refcount_t: increment from zero (the object was already released)");
  r->refs = old + 1;
}

static inline bool
__refcount_dec_and_test (refcount_t * r, int * oldp)
{
  int                 old = r->refs;

  if (oldp != NULL)
    *oldp = old;
  if (old <= 0)
    hegel_fail ("refcount_t: decrement below zero (one put too many)");
  r->refs = old - 1;
  return (old == 1);
}

#define refcount_inc(r)          __refcount_inc ((r), NULL)
#define refcount_dec_and_test(r) __refcount_dec_and_test ((r), NULL)

/* ---- atomics (single-threaded here) ---- */

static inline int
atomic_inc_return (atomic_t * v)
{
  return (++ v->counter);
}

/* ---- RCU: callbacks are queued, shim_rcu_drain () is the grace period ---- */

struct callback_head {
  struct callback_head * next;
  void                (* func) (struct callback_head * head);
};
#define rcu_head callback_head

static struct rcu_head *  shim_rcu_first;
static struct rcu_head ** shim_rcu_tail = &shim_rcu_first;
static long               shim_rcu_queued;    /* callbacks queued since shim_reset () */

static void
call_rcu (struct rcu_head * head, void (* func) (struct rcu_head * head))
{
  head->func = func;
  head->next = NULL;
  *shim_rcu_tail = head;
  shim_rcu_tail  = &head->next;
  shim_rcu_queued ++;
}

static void
shim_rcu_drain (void)
{
  while (shim_rcu_first != NULL) {
    struct rcu_head *   head = shim_rcu_first;

    shim_rcu_first = head->next;
    if (shim_rcu_first == NULL)
      shim_rcu_tail = &shim_rcu_first;
    head->func (head);                        /* may queue more */
  }
}

#define rcu_assign_pointer(p, v) ((p) = (v))
#define rcu_access_pointer(p)    (p)

/* ---- debug output: arguments stay type-checked, nothing is printed ---- */

#define shim_no_printk(fmt, ...) \
  do { if (0) printf (fmt, ##__VA_ARGS__); } while (0)

/* fs/afs/internal.h:1889, the !AFS_DEBUG variants */
#define _enter(FMT, ...) shim_no_printk ("==> %s(" FMT ")", __func__, ##__VA_ARGS__)
#define _leave(FMT, ...) shim_no_printk ("<== %s()" FMT "", __func__, ##__VA_ARGS__)
#define _debug(FMT, ...) shim_no_printk ("    " FMT, ##__VA_ARGS__)

static long         shim_pr_err_calls;

#define pr_err(fmt, ...) \
  do { shim_pr_err_calls ++; if (0) printf (fmt, ##__VA_ARGS__); } while (0)

/* ---- ctype and hex ---- */

/* include/linux/ctype.h:43: a range test, defined for every int (libc's
** isdigit is a table lookup, undefined for a negative char). */
static inline int
shim_isdigit (int c)
{
  return ('0' <= c && c <= '9');
}
#undef isdigit
#define isdigit(c) shim_isdigit (c)

/* lib/hexdump.c:47, by its contract: the value of a hex digit, or -1. */
static inline int
hex_to_bin (unsigned char ch)
{
  if (ch >= '0' && ch <= '9')
    return (ch - '0');
  if (ch >= 'a' && ch <= 'f')
    return (ch - 'a' + 10);
  if (ch >= 'A' && ch <= 'F')
    return (ch - 'A' + 10);
  return (-1);
}

/* ---- time ---- */

typedef int64_t     time64_t;

static time64_t     shim_now = 1000000;

static inline time64_t
ktime_get_real_seconds (void)
{
  return (shim_now);
}

#endif /* AFS_SHIM_BASE_H */
