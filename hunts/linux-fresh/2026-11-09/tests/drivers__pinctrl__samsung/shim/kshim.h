/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kshim.h — the kernel vocabulary pinctrl-samsung.c needs in userspace.
**
** Everything the driver calls is defined here or in the linux/ stand-ins
** next to it, as a macro or a static inline, so the driver's whole .c can be
** #included by a test: types, errors, allocation (calloc/realloc), no-op
** locks and clocks (clk_enable / clk_disable are counted, so a test can
** check they balance), OF / fwnode / platform / gpiolib / pinctrl-core entry
** points that the tested paths never reach (they report "nothing there"),
** and a fake MMIO layer: readl/writel on test-owned memory.
**
** WARN_ON(cond) true fails the test case through hegel_fail when hegel_c.h
** was included first (it always is in these tests). */

#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>
#include <sys/types.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef u64 phys_addr_t;
typedef u64 resource_size_t;
typedef unsigned int gfp_t;
typedef struct { int counter; } atomic_t;
typedef struct { int dummy; } raw_spinlock_t;
typedef struct { int dummy; } spinlock_t;
struct mutex { int dummy; };
struct kref { int refcount; };
struct list_head { struct list_head *next, *prev; };
struct radix_tree_root { void *rnode; };

struct module;
struct dentry;
struct seq_file;
struct irq_domain;
struct fwnode_handle;
struct property;
struct clk;

#define __iomem
#define __init
#define __initconst
#define __initdata
#define __maybe_unused __attribute__((unused))
#define __must_check
#define THIS_MODULE ((struct module *)0)
#define GFP_KERNEL 0u
#define ENOTSUPP 524

#define likely(x)   __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BIT(n) (1UL << (n))
#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))

/* ---- WARN_ON: reached by valid input = a finding ---- */
#ifdef HEGEL_C_H
static inline void kshim_warn (const char *file, int line)
{
  char buf[160];
  snprintf (buf, sizeof buf, "WARN_ON hit at %s:%d", file, line);
  hegel_fail (buf);
}
#else
static inline void kshim_warn (const char *file, int line) { (void)file; (void)line; abort (); }
#endif
#define WARN_ON(c) ({ int __w = !!(c); if (__w) kshim_warn (__FILE__, __LINE__); __w; })

/* ---- errors ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long e) { return (void *)e; }
static inline long PTR_ERR (const void *p) { return (long)p; }
static inline bool IS_ERR (const void *p) { return (unsigned long)p >= (unsigned long)-MAX_ERRNO; }
static inline bool IS_ERR_OR_NULL (const void *p) { return !p || IS_ERR (p); }

/* ---- allocation ---- */
#define kfree(p) free ((void *)(p))
#define kzalloc(sz, gfp) calloc (1, (sz))
#define krealloc(p, sz, gfp) realloc ((p), (sz))
static inline void *kmemdup_array (const void *src, size_t n, size_t sz, gfp_t gfp)
{
  void *p = malloc (n * sz ? n * sz : 1);
  (void)gfp;
  if (p)
    memcpy (p, src, n * sz);
  return p;
}
#define array3_size(a, b, c) ((size_t)(a) * (size_t)(b) * (size_t)(c))
#define devm_kzalloc(dev, sz, gfp) ((void)(dev), calloc (1, (sz)))
#define devm_kcalloc(dev, n, sz, gfp) ((void)(dev), calloc ((n), (sz)))
#define devm_kzalloc_obj(dev, v) ((void)(dev), calloc (1, sizeof (v)))
#define devm_kzalloc_objs(dev, v, n) ((void)(dev), calloc ((n), sizeof (v)))

/* ---- strings ---- */
static inline ssize_t strscpy (char *dst, const char *src, size_t n)
{
  size_t l = strlen (src);
  if (!n)
    return -E2BIG;
  if (l >= n) {
    memcpy (dst, src, n - 1);
    dst[n - 1] = 0;
    return -E2BIG;
  }
  memcpy (dst, src, l + 1);
  return (ssize_t)l;
}
static inline size_t strlcat (char *dst, const char *src, size_t n)
{
  size_t d = strnlen (dst, n), s = strlen (src);
  if (d == n)
    return n + s;
  size_t c = s < n - d - 1 ? s : n - d - 1;
  memcpy (dst + d, src, c);
  dst[d + c] = 0;
  return d + s;
}

/* ---- logging: silent ---- */
#define pr_debug(...) do { } while (0)
#define pr_err(...)   do { } while (0)
#define pr_info(...)  do { } while (0)
#define dev_err(d, ...)  do { (void)(d); } while (0)
#define dev_warn(d, ...) do { (void)(d); } while (0)
#define dev_info(d, ...) do { (void)(d); } while (0)
#define seq_printf(s, ...) do { (void)(s); } while (0)

/* ---- locks ---- */
#define raw_spin_lock_init(l) do { (void)(l); } while (0)
#define raw_spin_lock_irqsave(l, f) do { (void)(l); (f) = 0; } while (0)
#define raw_spin_unlock_irqrestore(l, f) do { (void)(l); (void)(f); } while (0)

/* ---- clocks: counted ---- */
static long kshim_clk_balance;
static int kshim_clk_fail;               /* make clk_enable fail */
static inline int clk_enable (struct clk *c)
{
  (void)c;
  if (kshim_clk_fail)
    return -EIO;
  kshim_clk_balance++;
  return 0;
}
static inline void clk_disable (struct clk *c) { (void)c; kshim_clk_balance--; }
#define devm_clk_get_optional_prepared(dev, name) ((struct clk *)NULL)

/* ---- fake MMIO ---- */
static inline u32 readl (const volatile void *addr) { return *(const volatile u32 *)addr; }
static inline void writel (u32 v, volatile void *addr) { *(volatile u32 *)addr = v; }

/* ---- device model ---- */
struct device_node {
  const char *full_name;
};
struct device {
  struct device_node *of_node;
  void *driver_data;
};
static inline void *dev_get_drvdata (const struct device *d) { return d->driver_data; }

struct resource {
  resource_size_t start, end;
};
#define IORESOURCE_MEM 0x200
static inline resource_size_t resource_size (const struct resource *r)
{
  return r->end - r->start + 1;
}

#endif /* KSHIM_H */
