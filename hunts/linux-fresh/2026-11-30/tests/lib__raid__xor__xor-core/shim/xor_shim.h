/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Userspace stand-ins for everything lib/raid/xor/xor-core.c and its generic
** siblings (xor-8regs.c, xor-32regs.c, the two -prefetch.c files, xor_impl.h)
** take from the kernel.  Every <linux/...> header those files include is a
** one-line forward to this file (shim/linux/...), so nothing comes from the
** kernel's include/ or tools/include/ trees: only libc and hegel_c.h.
**
** What is faithful and what is a stand-in:
**   - kmalloc: exact-size heap block (ASan sees a one-byte overrun), aligned
**     as kmalloc documents (include/linux/slab.h:1007-1010: "at least the
**     largest power-of-two divisor of @size"; the benchmark buffer, 20480
**     bytes, is therefore 4096-aligned, and the templates it is handed to
**     want 64); counted; one chosen call can fail.
**   - static_call: the !CONFIG_HAVE_STATIC_CALL form (a function pointer,
**     include/linux/static_call.h:306), plus a NULL check with a message.
**   - WARN_ON_ONCE: evaluates and returns its condition, and fails the test
**     when it fires (the tests only pass input xor_gen documents as valid).
**   - ktime_get_ns: a scripted clock (see below); the benchmark is the only
**     reader.
**   - in_task / irqs_disabled / softirq_count: process context, always.
**   - preempt_disable / _enable: a depth counter the tests check is balanced.
**   - pr_info / pr_warn: formatted (so a bad argument is seen), not printed.
**   - __init, __exit, __initdata, EXPORT_SYMBOL, MODULE_*, initcalls: nothing.
*/
#ifndef XOR_SHIM_H
#define XOR_SHIM_H

#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

/* ---- types ---- */

typedef unsigned long long u64;
typedef unsigned int gfp_t;

#define GFP_KERNEL 0u
#define SZ_4K      0x00001000

/* ---- failing from kernel code ---- */

/* Set to 1 by a test body: a shim failure is then a property failure
** (hegel_fail).  Outside a case (setup in main) it aborts the binary. */
static int xor_shim_in_case __attribute__ ((unused));

static void xor_shim_die (const char *msg)
{
  if (xor_shim_in_case)
    hegel_fail (msg);
  fprintf (stderr, "xor shim: %s\n", msg);
  abort ();
}

static int xor_shim_warn (int cond, const char *expr, const char *file, int line)
{
  if (cond) {
    char msg[512];

    snprintf (msg, sizeof (msg), "WARN_ON_ONCE(%s) fired at %s:%d", expr, file, line);
    xor_shim_die (msg);
  }
  return cond;
}

#define WARN_ON_ONCE(cond) xor_shim_warn (!!(cond), #cond, __FILE__, __LINE__)

/* ---- annotations that mean nothing in userspace ---- */

#define __init
#define __exit
#define __initdata

#define EXPORT_SYMBOL(sym)     _Static_assert (1, "shim: EXPORT_SYMBOL")
#define MODULE_DESCRIPTION(s)  _Static_assert (1, "shim: MODULE_DESCRIPTION")
#define MODULE_LICENSE(s)      _Static_assert (1, "shim: MODULE_LICENSE")

/* The initcall macros keep a typed reference to the function (so a wrong
** signature is a compile error, as in the kernel) and run nothing: the tests
** call xor_init () and calibrate_xor_blocks () themselves, in initcall order. */
#define __initcall(fn) \
  static int (*const xor_shim_initcall_##fn) (void) __attribute__ ((unused)) = fn
#define core_initcall(fn) \
  static int (*const xor_shim_core_initcall_##fn) (void) __attribute__ ((unused)) = fn
#define module_exit(fn) \
  static void (*const xor_shim_exitcall_##fn) (void) __attribute__ ((unused)) = fn

/* ---- execution context ---- */

#define in_task()        1
#define irqs_disabled()  0
#define softirq_count()  0

static int xor_shim_preempt_depth __attribute__ ((unused));

#define preempt_disable() ((void) ++xor_shim_preempt_depth)
#define preempt_enable()  ((void) --xor_shim_preempt_depth)

#define mb() __sync_synchronize ()

#define prefetch(x)   __builtin_prefetch (x)
#define prefetchw(x)  __builtin_prefetch ((x), 1)

/* ---- arithmetic ---- */

/* As the kernel's min / max for the two uses here (unsigned int against the
** constant 4, u64 against the constant 1): each side evaluated once, the
** result has the type of the conditional expression. */
#define min(x, y) \
  ({ __auto_type xor_shim_min_a = (x); __auto_type xor_shim_min_b = (y); \
     xor_shim_min_a < xor_shim_min_b ? xor_shim_min_a : xor_shim_min_b; })
#define max(x, y) \
  ({ __auto_type xor_shim_max_a = (x); __auto_type xor_shim_max_b = (y); \
     xor_shim_max_a > xor_shim_max_b ? xor_shim_max_a : xor_shim_max_b; })

static inline u64 div64_u64 (u64 dividend, u64 divisor)
{
  return dividend / divisor;        /* a zero divisor is caught by UBSan */
}

/* ---- printk ---- */

static char         xor_shim_last_log[256] __attribute__ ((unused));
static unsigned int xor_shim_log_lines __attribute__ ((unused));

static void xor_shim_printk (const char *fmt, ...) __attribute__ ((format (printf, 1, 2)));

static void xor_shim_printk (const char *fmt, ...)
{
  va_list ap;

  va_start (ap, fmt);
  vsnprintf (xor_shim_last_log, sizeof (xor_shim_last_log), fmt, ap);
  va_end (ap);
  xor_shim_log_lines++;
}

#define pr_info(fmt, ...) xor_shim_printk (fmt, ##__VA_ARGS__)
#define pr_warn(fmt, ...) xor_shim_printk (fmt, ##__VA_ARGS__)

/* ---- the clock ----
**
** do_xor_speed () reads ktime_get_ns () once before and once after its
** loop.  Time passes in two ways, both set by the test:
**   - a script indexed by measurement: the read that ends the k-th
**     measurement (the (2k+1)-th read) adds xor_shim_script[k] ns.  For the
**     real generic templates, which cannot be hooked.
**   - a mock template adds its own cost the first time it is called after a
**     clock read (xor_shim_charge, used by common.h's mock templates), so
**     the time a measurement takes belongs to the template that ran in it.
*/
#define XOR_SHIM_MAX_SCRIPT 16

static u64          xor_shim_now __attribute__ ((unused));
static unsigned int xor_shim_clock_reads __attribute__ ((unused));
static int          xor_shim_charged __attribute__ ((unused));
static u64          xor_shim_script[XOR_SHIM_MAX_SCRIPT] __attribute__ ((unused));
static unsigned int xor_shim_n_script __attribute__ ((unused));

static u64 ktime_get_ns (void)
{
  unsigned int k = xor_shim_clock_reads++;

  if ((k & 1) && k / 2 < xor_shim_n_script)
    xor_shim_now += xor_shim_script[k / 2];
  xor_shim_charged = 0;
  return xor_shim_now;
}

/* Called by a mock template: the work between two clock reads costs `ns`,
** charged once however many times the template is called in between. */
static void xor_shim_charge (u64 ns)
{
  if (!xor_shim_charged) {
    xor_shim_now += ns;
    xor_shim_charged = 1;
  }
}

static void xor_shim_clock_reset (void)
{
  xor_shim_now = 0;
  xor_shim_clock_reads = 0;
  xor_shim_charged = 0;
  xor_shim_n_script = 0;
}

/* ---- random bytes: deterministic, no draws (content is irrelevant to the
** benchmark; what matters is that exactly `len` bytes are written) ---- */

static u64 xor_shim_rng __attribute__ ((unused)) = 0x243f6a8885a308d3ULL;

static u64 xor_shim_splitmix (u64 *state)
{
  u64 z = (*state += 0x9e3779b97f4a7c15ULL);

  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}

static void get_random_bytes (void *buf, size_t len)
{
  unsigned char *p = buf;
  size_t         i;

  for (i = 0; i < len; i++)
    p[i] = (unsigned char) xor_shim_splitmix (&xor_shim_rng);
}

/* ---- allocator ---- */

static long   xor_shim_alloc_calls __attribute__ ((unused));   /* kmalloc calls so far */
static long   xor_shim_live_allocs __attribute__ ((unused));   /* allocated, not yet freed */
static long   xor_shim_fail_at __attribute__ ((unused)) = -1;  /* 0-based call that fails */
static size_t xor_shim_last_alloc_size __attribute__ ((unused));

static void *kmalloc (size_t size, gfp_t flags)
{
  long   idx = xor_shim_alloc_calls++;
  size_t align = size & (~size + 1);          /* largest power-of-two divisor */
  void  *p;

  (void) flags;
  xor_shim_last_alloc_size = size;
  if (idx == xor_shim_fail_at)
    return NULL;
  if (align <= 16)
    p = malloc (size);                        /* malloc's own alignment covers it */
  else
    p = aligned_alloc (align, size);          /* size is a multiple of align */
  if (!p)
    xor_shim_die ("the host is out of memory (not a kernel finding)");
  xor_shim_live_allocs++;
  return p;
}

static void kfree (const void *p)
{
  if (!p)
    return;
  xor_shim_live_allocs--;
  free ((void *) p);
}

static void xor_shim_alloc_reset (void)
{
  xor_shim_alloc_calls = 0;
  xor_shim_live_allocs = 0;
  xor_shim_fail_at = -1;
  xor_shim_last_alloc_size = 0;
}

/* ---- static calls: the generic (function pointer) implementation ---- */

#define DEFINE_STATIC_CALL_NULL(name, _func) \
  __typeof__ (_func) *xor_shim_sc_##name = NULL

#define static_call_update(name, func) \
  ((void) (xor_shim_sc_##name = (func)))

/* Calling a NULL static call through static_call () oopses in the kernel
** (only static_call_cond () tolerates NULL); here it is a failure with a
** message instead of a bare SIGSEGV. */
#define static_call(name) \
  (*({ if (!xor_shim_sc_##name) \
         xor_shim_die ("static_call(" #name ") called while it is NULL"); \
       xor_shim_sc_##name; }))

#endif /* XOR_SHIM_H */
