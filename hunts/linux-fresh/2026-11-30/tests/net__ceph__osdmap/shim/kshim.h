/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Userspace stand-ins for the generic kernel API that net/ceph/osdmap.c,
** net/ceph/decode.c and net/ceph/crush/ use.  Types, lists, rbtrees, ERR_PTR
** and the overflow helpers come from the kernel's own tools/include; this
** file adds what that lacks.  Every shim/linux/ header that is not a forwarder
** to a real kernel header includes this one file.
**
** What behaves differently from the kernel, on purpose:
**   - kmalloc (n): malloc of exactly n bytes, so ASan sees a one-byte
**     overrun; kmalloc (0) is ZERO_SIZE_PTR (16), as in the kernel.
**   - an allocation above SHIM_KMALLOC_MAX / SHIM_KVMALLOC_MAX returns NULL
**     (the kernel may fail any allocation without __GFP_NOFAIL), and so does
**     allocation number shim_fail_at when a test sets it.
**   - WARN_ON evaluates and returns its condition, counts, and fails the test
**     case unless the test cleared shim_warn_fatal; BUG / BUG_ON always fail.
**   - locks, wait queues, printk and dout do nothing; schedule () fails the
**     case (a single-threaded test that reaches it would sleep forever). */
#ifndef KSHIM_H
#define KSHIM_H

#include "hegel_c.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <linux/socket.h>     /* system uapi: struct __kernel_sockaddr_storage */

/* The kernel's userspace headers ($(KERNEL)/tools/include). */
#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/kernel.h>
#include <linux/err.h>
#include <linux/overflow.h>
#include <linux/list.h>
#include <linux/rbtree.h>
#include <linux/export.h>

/* In the kernel, sockaddr_storage is __kernel_sockaddr_storage (it has the
** __data member net/ceph/decode.c names); glibc's has the same size and the
** same ss_family, under other member names.  Every system header is included
** above, so from here on the name means the kernel's struct. */
#define sockaddr_storage __kernel_sockaddr_storage

/* ---- BUG / WARN ---- */

static int  shim_warn_fatal = 1;   /* 0: WARN_ON only counts */
static long shim_warn_count;

static __attribute__ ((noreturn, unused)) void
shim_die (const char *kind, const char *file, int line, const char *expr)
{
  char origin[512];
  char msg[1024];

  snprintf (origin, sizeof (origin), "%s at %s:%d", kind, file, line);
  snprintf (msg, sizeof (msg), "kernel %s reached at %s:%d: %s", kind, file, line, expr);
  hegel_fail_with_origin (origin, msg);
  abort ();
}

static __attribute__ ((unused)) void
shim_warn (const char *file, int line, const char *expr)
{
  shim_warn_count++;
  if (shim_warn_fatal)
    shim_die ("WARN", file, line, expr);
}

#undef BUG
#undef BUG_ON
#undef WARN_ON
#undef WARN_ON_ONCE
#define BUG()          shim_die ("BUG", __FILE__, __LINE__, "BUG()")
#define BUG_ON(cond) \
  do { if (cond) shim_die ("BUG", __FILE__, __LINE__, "BUG_ON(" #cond ")"); } while (0)
#define WARN_ON(cond) \
  ({ int shim__w = !!(cond); \
     if (shim__w) shim_warn (__FILE__, __LINE__, "WARN_ON(" #cond ")"); \
     shim__w; })
#define WARN_ON_ONCE(cond) WARN_ON (cond)

/* ---- printing: nothing is printed, no argument is evaluated ---- */

struct va_format {
  const char *fmt;
  va_list    *va;
};

#define printk(...)              do { } while (0)
#define pr_err(...)              do { } while (0)
#define pr_warn(...)             do { } while (0)
#define pr_info(...)             do { } while (0)
#define pr_debug(...)            do { } while (0)
#define pr_err_ratelimited(...)  do { } while (0)
#define print_hex_dump(...)      do { } while (0)

/* ---- small generic helpers tools/include lacks ---- */

#ifndef BITS_PER_LONG
#define BITS_PER_LONG 64
#endif

#ifndef S64_MIN
#define S64_MIN ((s64) (-9223372036854775807LL - 1))
#endif

#ifndef swap
#define swap(a, b) \
  do { __typeof__ (a) shim__tmp = (a); (a) = (b); (b) = shim__tmp; } while (0)
#endif

#ifndef __cpu_to_le32
#define __cpu_to_le32(x) ((__le32) (__u32) (x))      /* little-endian host */
#endif

static inline s64 div64_s64 (s64 dividend, s64 divisor)
{
  return dividend / divisor;
}

static inline void *memchr_inv (const void *start, int c, size_t bytes)
{
  const unsigned char *s = start;
  size_t               i;

  for (i = 0; i < bytes; i++)
    if (s[i] != (unsigned char) c)
      return (void *) (s + i);
  return NULL;
}

/* unaligned access, little-endian host */
static inline u16 get_unaligned_le16 (const void *p) { u16 v; memcpy (&v, p, sizeof (v)); return v; }
static inline u32 get_unaligned_le32 (const void *p) { u32 v; memcpy (&v, p, sizeof (v)); return v; }
static inline u64 get_unaligned_le64 (const void *p) { u64 v; memcpy (&v, p, sizeof (v)); return v; }
static inline void put_unaligned_le16 (u16 v, void *p) { memcpy (p, &v, sizeof (v)); }
static inline void put_unaligned_le32 (u32 v, void *p) { memcpy (p, &v, sizeof (v)); }
static inline void put_unaligned_le64 (u64 v, void *p) { memcpy (p, &v, sizeof (v)); }

#define get_unaligned(ptr) \
  (((const struct { __typeof__ (*(ptr)) x; } __attribute__ ((packed)) *) (ptr))->x)

/* ---- time ---- */

typedef s64 time64_t;
struct timespec64 {
  time64_t tv_sec;
  long     tv_nsec;
};

/* ---- locking, waiting, CPUs: single-threaded ---- */

typedef struct { int shim_unused; } spinlock_t;
typedef struct { int shim_unused; } wait_queue_head_t;

#define spin_lock_init(l)             do { } while (0)
#define spin_lock(l)                  do { } while (0)
#define spin_unlock(l)                do { } while (0)
#define init_waitqueue_head(q)        do { } while (0)
#define DEFINE_WAIT(name)             int name = 0
#define prepare_to_wait(q, w, state)  do { (void) (w); } while (0)
#define finish_wait(q, w)             do { (void) (w); } while (0)
#define wake_up(q)                    do { } while (0)
#define wq_has_sleeper(q)             0
#define TASK_UNINTERRUPTIBLE          2
#define schedule() \
  shim_die ("BUG", __FILE__, __LINE__, "schedule(): a single-threaded test would sleep forever")
#define num_online_cpus()             1

static inline void atomic_set (atomic_t *v, int i)   { v->counter = i; }
static inline int  atomic_read (const atomic_t *v)   { return v->counter; }
static inline void atomic_inc (atomic_t *v)          { v->counter++; }
static inline void atomic_dec (atomic_t *v)          { v->counter--; }

/* ---- allocation ---- */

/* tools/include/linux/types.h makes gfp_t an enum with GFP_KERNEL and
** GFP_ATOMIC; these are the other names the ceph code passes. */
#define GFP_NOFS      ((gfp_t) 0)
#define GFP_NOIO      ((gfp_t) 0)
#define __GFP_NOFAIL  0x8000

#define SHIM_ZERO_SIZE_PTR  ((void *) 16)              /* the kernel's ZERO_SIZE_PTR */
#define SHIM_KMALLOC_MAX    ((size_t) 4 << 20)         /* KMALLOC_MAX_SIZE, x86-64 */
#define SHIM_KVMALLOC_MAX   ((size_t) 16 << 20)         /* keeps a corrupted max_osd cheap */

static long shim_live_allocs;     /* blocks allocated and not yet freed */
static long shim_alloc_seq;       /* allocations asked for so far (size > 0) */
static long shim_fail_at = -1;    /* this allocation returns NULL; -1: none */
static long shim_failed_allocs;   /* allocations that returned NULL */

static inline void *shim_alloc (size_t size, gfp_t gfp, size_t cap, int zero)
{
  void *p;
  long  seq;

  if (size == 0)
    return SHIM_ZERO_SIZE_PTR;
  seq = shim_alloc_seq++;
  if (!((unsigned int) gfp & __GFP_NOFAIL) && (seq == shim_fail_at || size > cap)) {
    shim_failed_allocs++;
    return NULL;
  }
  p = zero ? calloc (1, size) : malloc (size);
  if (p == NULL) {
    shim_failed_allocs++;
    return NULL;
  }
  shim_live_allocs++;
  return p;
}

static inline void kfree (const void *p)
{
  if (p == NULL || p == SHIM_ZERO_SIZE_PTR)
    return;
  shim_live_allocs--;
  free ((void *) p);
}

static inline void kvfree (const void *p) { kfree (p); }

static inline void *kmalloc (size_t size, gfp_t gfp)
{
  return shim_alloc (size, gfp, SHIM_KMALLOC_MAX, 0);
}

static inline void *kzalloc (size_t size, gfp_t gfp)
{
  return shim_alloc (size, gfp, SHIM_KMALLOC_MAX, 1);
}

static inline void *kcalloc (size_t n, size_t size, gfp_t gfp)
{
  return kzalloc (size_mul (n, size), gfp);
}

static inline void *kvmalloc (size_t size, gfp_t gfp)
{
  return shim_alloc (size, gfp, SHIM_KVMALLOC_MAX, 0);
}

static inline char *kstrndup (const char *s, size_t max, gfp_t gfp)
{
  size_t len = strnlen (s, max);
  char  *buf = kmalloc (len + 1, gfp);

  if (buf != NULL) {
    memcpy (buf, s, len);
    buf[len] = '\0';
  }
  return buf;
}

static inline size_t shim_size_add (size_t a, size_t b)
{
  size_t sum;

  if (__builtin_add_overflow (a, b, &sum))
    return SIZE_MAX;
  return sum;
}

/* include/linux/slab.h: sizeof (P) * COUNT, saturating; P is a type or an
** lvalue; the GFP argument is always given in the ceph code. */
#define kzalloc_obj(P, GFP) \
  ((__typeof__ (P) *) kzalloc (sizeof (P), GFP))
#define kzalloc_objs(P, COUNT, GFP) \
  ((__typeof__ (P) *) kzalloc (size_mul (sizeof (P), (COUNT)), GFP))
#define kmalloc_objs(P, COUNT, GFP) \
  ((__typeof__ (P) *) kmalloc (size_mul (sizeof (P), (COUNT)), GFP))
#define kmalloc_flex(P, FAM, COUNT, GFP) \
  ((__typeof__ (P) *) kmalloc (shim_size_add (sizeof (P), \
       size_mul (sizeof (((__typeof__ (P) *) 0)->FAM[0]), (COUNT))), GFP))

#endif /* KSHIM_H */
