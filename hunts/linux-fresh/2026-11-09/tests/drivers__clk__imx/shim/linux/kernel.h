/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: container_of, ARRAY_SIZE, min/max/clamp (each argument converted
** as include/linux/minmax.h does: clamp_t converts val, lo and hi to the
** type first), printk levels (pr_warn* counted). */
#ifndef SHIM_LINUX_KERNEL_H
#define SHIM_LINUX_KERNEL_H
#include <stdio.h>
#include <linux/types.h>
#include <linux/bug.h>
#include <linux/math.h>
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#define __shim_clamp(v, l, h) ((v) >= (h) ? (h) : ((v) <= (l) ? (l) : (v)))
#define clamp(val, lo, hi) ({ __auto_type __cv = (val); __auto_type __cl = (lo); \
                              __auto_type __ch = (hi); __shim_clamp (__cv, __cl, __ch); })
#define clamp_t(type, val, lo, hi) ({ type __cv = (val); type __cl = (lo); type __ch = (hi); \
                                      __shim_clamp (__cv, __cl, __ch); })
#define min_t(type, a, b) ({ type __a = (a); type __b = (b); __a < __b ? __a : __b; })
#define max_t(type, a, b) ({ type __a = (a); type __b = (b); __a > __b ? __a : __b; })
#define min(a, b) ({ __auto_type __a = (a); __auto_type __b = (b); __a < __b ? __a : __b; })
#define max(a, b) ({ __auto_type __a = (a); __auto_type __b = (b); __a > __b ? __a : __b; })
#define USEC_PER_MSEC 1000L
static int shim_pr_warn_count, shim_pr_err_count;
#define pr_debug(...) do { if (0) printf (__VA_ARGS__); } while (0)
#define pr_info(...)  do { if (0) printf (__VA_ARGS__); } while (0)
#define pr_warn(...)  ((void) shim_pr_warn_count++)
#define pr_warn_ratelimited(...) ((void) shim_pr_warn_count++)
#define pr_err(...)   ((void) shim_pr_err_count++)
#endif
