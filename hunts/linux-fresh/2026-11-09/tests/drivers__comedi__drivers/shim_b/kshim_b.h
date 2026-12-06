/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for the kernel facilities used by
** drivers/comedi/drivers/{ni_tio.c, ni_tiocmd.c, mite.c}.  Every
** linux/*.h in shim_b/ includes this file.  System headers are pulled in
** first, so nothing below can shadow what glibc needs. */
#ifndef KSHIM_B_H
#define KSHIM_B_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include "hegel_c.h"

#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef uint16_t __le16;
typedef uint32_t __le32;
typedef uint64_t __le64;
typedef uint32_t __u32;
typedef uint64_t dma_addr_t;
typedef uint64_t resource_size_t;
typedef unsigned int gfp_t;

#define __iomem
#define __user
#define __force
#define __must_check
#define __always_inline inline

#define GFP_KERNEL 0u

#ifndef BIT
#define BIT(n) (1UL << (n))
#endif

#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define DIV_ROUND_CLOSEST(x, divisor) ({		\
	__typeof__(x) __x = (x);			\
	__typeof__(divisor) __d = (divisor);		\
	(((__typeof__(x))-1) > 0 ||			\
	 ((__typeof__(divisor))-1) > 0 ||		\
	 (((__x) > 0) == ((__d) > 0))) ?		\
		(((__x) + ((__d) / 2)) / (__d)) :	\
		(((__x) - ((__d) / 2)) / (__d));	\
})

#define do_div(n, base) ({				\
	uint32_t __base = (base);			\
	uint32_t __rem;					\
	__rem = ((uint64_t)(n)) % __base;		\
	(n) = ((uint64_t)(n)) / __base;			\
	__rem;						\
})

#define ilog2(n) ((n) ? (int)(63 - __builtin_clzll((unsigned long long)(n))) : -1)

#define PAGE_SHIFT 12
#define PAGE_SIZE  (1UL << PAGE_SHIFT)

#define cpu_to_le32(x) ((u32)(x))
#define le32_to_cpu(x) ((u32)(x))

#define smp_mb()  __sync_synchronize ()
#define smp_wmb() __sync_synchronize ()
#define smp_rmb() __sync_synchronize ()

/* ---- module / export ---- */
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define KBUILD_MODNAME "comedi"

/* ---- logging: swallowed; pr_warn is counted (mite.c uses it for "bug!") ---- */
static int kshim_b_pr_warn_count;
#define dev_err(d, ...)    ((void)0)
#define dev_warn(d, ...)   ((void)0)
#define dev_info(d, ...)   ((void)0)
#define dev_notice(d, ...) ((void)0)
#define dev_dbg(d, ...)    ((void)0)
#ifndef pr_fmt
#define pr_fmt(fmt) fmt
#endif
#define pr_warn(...)  ((void)(kshim_b_pr_warn_count++))
#define pr_err(...)   ((void)(kshim_b_pr_warn_count++))
#define pr_info(...)  ((void)0)
#define pr_debug(...) ((void)0)

/* A WARN/BUG reached by valid input is a finding: fail the property. */
#define WARN_ON(c) ({ int __w = !!(c); if (__w) hegel_fail ("WARN_ON hit"); __w; })
#define WARN_ON_ONCE(c) WARN_ON (c)
#define BUG_ON(c) do { if (c) hegel_fail ("BUG_ON hit"); } while (0)
#define BUG() hegel_fail ("BUG hit")

/* ---- allocation ---- */
#define kmalloc(sz, gfp)  malloc (sz)
#define kzalloc(sz, gfp)  calloc (1, (sz))
#define kfree(p)          free ((void *)(p))
#define kmalloc_obj(VAR_OR_TYPE, ...)         ((__typeof__(VAR_OR_TYPE) *)malloc (sizeof (VAR_OR_TYPE)))
#define kmalloc_objs(VAR_OR_TYPE, COUNT, ...) ((__typeof__(VAR_OR_TYPE) *)malloc (sizeof (VAR_OR_TYPE) * (size_t)(COUNT)))
#define kzalloc_obj(P, ...)                   ((__typeof__(P) *)calloc (1, sizeof (P)))
#define kzalloc_objs(P, COUNT, ...)           ((__typeof__(P) *)calloc ((size_t)(COUNT), sizeof (P)))

/* ---- locks: single-threaded tests ---- */
typedef struct { int dummy; } spinlock_t;
#define spin_lock_init(l)              ((void)(l))
#define spin_lock(l)                   ((void)(l))
#define spin_unlock(l)                 ((void)(l))
#define spin_lock_irqsave(l, flags)    do { (void)(l); (flags) = 0; } while (0)
#define spin_unlock_irqrestore(l, flags) do { (void)(l); (void)(flags); } while (0)

/* ---- MMIO: the "bus" is plain memory owned by the test ---- */
static inline u32 readl (const volatile void *addr)
{
  u32 v;
  memcpy (&v, (const void *)addr, sizeof v);
  return v;
}
static inline void writel (u32 v, volatile void *addr)
{
  memcpy ((void *)addr, &v, sizeof v);
}

/* ---- device model ---- */
struct device { int refcount; };
static inline struct device *get_device (struct device *d)
{
  if (d)
    d->refcount++;
  return d;
}
static inline void put_device (struct device *d)
{
  if (d)
    d->refcount--;
}

#endif /* KSHIM_B_H */
