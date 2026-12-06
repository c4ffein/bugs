/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal kernel-API stand-ins for compiling drivers/media/test-drivers/visl
** in userspace.  Written from the kernel's documented semantics; no kernel
** code copied.  A WARN reached from the code under test fails the case. */
#ifndef KSHIM_H
#define KSHIM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <limits.h>
#include <errno.h>
#include <sys/types.h>

#include <linux/types.h>
#include <linux/compiler.h>

#include "hegel_c.h"

#ifndef container_of
#define container_of(ptr, type, member) \
  ((type *) (void *) ((char *) (ptr) - offsetof (type, member)))
#endif
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#ifndef max
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#endif
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define GFP_KERNEL 0

/* WARN / BUG: reached by valid input = a finding. */
static inline void kshim_warn (const char * file, int line, const char * what)
{
  char origin[256], msg[512];
  snprintf (origin, sizeof origin, "WARN at %s:%d", file, line);
  snprintf (msg, sizeof msg, "kernel WARN reached: %s (%s:%d)", what, file, line);
  hegel_fail_with_origin (origin, msg);
}
#define WARN_ON(x) ({ int __c = !!(x); if (__c) kshim_warn (__FILE__, __LINE__, #x); __c; })
#define WARN_ON_ONCE(x) WARN_ON (x)
#define BUG_ON(x) do { if (x) abort (); } while (0)

/* Kernel scnprintf: returns the number of characters written (never more
** than size - 1), 0 when size is 0.  The kernel's vsnprintf WARNs and
** returns 0 when size > INT_MAX (an underflowed length); mirror that. */
static inline int kshim_vscnprintf (char * buf, size_t size, const char * fmt, va_list ap)
{
  int i;
  if (size == 0)
    return 0;
  if (size > INT_MAX) {
    kshim_warn (__FILE__, __LINE__, "vsnprintf size > INT_MAX");
    return 0;
  }
  i = vsnprintf (buf, size, fmt, ap);
  if (i < 0)
    return 0;
  if ((size_t) i < size)
    return i;
  return (int) size - 1;
}

static inline int scnprintf (char * buf, size_t size, const char * fmt, ...)
{
  va_list ap;
  int r;
  va_start (ap, fmt);
  r = kshim_vscnprintf (buf, size, fmt, ap);
  va_end (ap);
  return r;
}

static inline ssize_t strscpy (char * dst, const char * src, size_t n)
{
  size_t l;
  if (n == 0)
    return -E2BIG;
  l = strlen (src);
  if (l >= n) {
    memcpy (dst, src, n - 1);
    dst[n - 1] = 0;
    return -E2BIG;
  }
  memcpy (dst, src, l + 1);
  return (ssize_t) l;
}

/* Memory. */
#define kzalloc(sz, gfp) calloc (1, (sz))
#define kmalloc(sz, gfp) malloc (sz)
#define kfree(p)         free (p)
/* vzalloc(0) WARNs and returns NULL, as __vmalloc_node_range does. */
static inline void * vzalloc (size_t sz)
{
  if (WARN_ON_ONCE (sz == 0))
    return NULL;
  return calloc (1, sz);
}
#define vfree(p)         free (p)
/* kzalloc_obj(*p) allocates sizeof(*p), zeroed (include/linux/slab.h). */
#define kzalloc_obj(P, ...) calloc (1, sizeof (P))

/* Error pointers (include/linux/err.h). */
#define MAX_ERRNO 4095
static inline void * ERR_PTR (long error) { return (void *) error; }
static inline long PTR_ERR (const void * ptr) { return (long) ptr; }
static inline bool IS_ERR (const void * ptr)
{
  return (unsigned long) ptr >= (unsigned long) -MAX_ERRNO;
}

/* Time: HZ = 1000, so a jiffy is a millisecond. */
#define HZ 1000
extern u64 kshim_jiffies;
static inline u64 get_jiffies_64 (void) { return kshim_jiffies; }
static inline unsigned int jiffies_to_msecs (unsigned long j) { return (unsigned int) j; }
static inline void usleep_range (unsigned long a, unsigned long b) { (void) a; (void) b; }

/* Locks. */
struct mutex { int held; };
static inline void mutex_lock (struct mutex * m) { m->held = 1; }
static inline void mutex_unlock (struct mutex * m) { m->held = 0; }
static inline void mutex_init (struct mutex * m) { m->held = 0; }

#endif /* KSHIM_H */
