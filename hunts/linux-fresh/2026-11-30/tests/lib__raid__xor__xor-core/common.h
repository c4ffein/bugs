/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by the tests of lib/raid/xor/xor-core.c: the include of the kernel
** source (straight from the checkout, so its static functions and variables
** are in reach), and the scaffolding around it.
**
** A test defines, before including this file, exactly one of:
**
**   XOR_TEST_GENERIC_IMPLS  CONFIG_XOR_BLOCKS_ARCH off: xor-core.c's own
**                           arch_xor_init () registers the four generic C
**                           templates, which are compiled in too (the
**                           configuration of every architecture without
**                           optimized XOR code).
**   XOR_TEST_ARCH_HOOK      CONFIG_XOR_BLOCKS_ARCH on, with the test as the
**                           architecture: shim/xor_arch.h's arch_xor_init ()
**                           replays drawn xor_register () / xor_force ()
**                           calls on six mock templates that record how
**                           they are called.
**
** and optionally XOR_TEST_MODULE (compile xor-core.c as a module would be:
** xor_init () calibrates itself; otherwise built in: xor_init () picks a
** temporary default and calibrate_xor_blocks () is a later initcall).
*/
#ifndef XOR_TEST_COMMON_H
#define XOR_TEST_COMMON_H

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"
#include <xor_shim.h>

#if defined (XOR_TEST_GENERIC_IMPLS) == defined (XOR_TEST_ARCH_HOOK)
#error "define exactly one of XOR_TEST_GENERIC_IMPLS and XOR_TEST_ARCH_HOOK"
#endif

#ifdef XOR_TEST_MODULE
#define MODULE 1
#endif

#ifdef XOR_TEST_ARCH_HOOK
#define CONFIG_XOR_BLOCKS_ARCH 1
static void xor_test_arch_init (void);    /* called by shim/xor_arch.h */
#endif

/* The code under test (found through -I$(KERNEL)/lib/raid/xor). */
#include "xor-core.c"

#ifdef XOR_TEST_GENERIC_IMPLS
#include "xor-8regs.c"
#include "xor-32regs.c"
#include "xor-8regs-prefetch.c"
#include "xor-32regs-prefetch.c"
#endif

/* ---- the kernel's init order ---- */

/* Built in: core_initcall (xor_init) runs first and calibrate_xor_blocks ()
** much later, as a device-level initcall (xor-core.c:183-190).  As a module:
** xor_init () is the whole of it.  A test calls xor_init (), looks at the
** state in between if it wants to, then calls this. */
static int xor_test_late_initcall (void)
{
#ifdef MODULE
  return 0;
#else
  return calibrate_xor_blocks ();
#endif
}

/* Back to the state of a kernel that has not run xor_init () yet.  Fork mode
** gives every case a fresh copy anyway; this keeps a case independent of the
** one before in any mode. */
static void xor_test_reset_core (void)
{
  template_list = NULL;
  forced_template = NULL;
  static_call_update (xor_gen_impl, NULL);
  xor_shim_clock_reset ();
  xor_shim_alloc_reset ();
  xor_shim_preempt_depth = 0;
  xor_shim_log_lines = 0;
}

/* ================================================================== */
#ifdef XOR_TEST_GENERIC_IMPLS

#define XOR_TEST_NGENERIC 4

static struct xor_block_template *const xor_test_generic[XOR_TEST_NGENERIC] = {
  &xor_block_8regs, &xor_block_8regs_p, &xor_block_32regs, &xor_block_32regs_p,
};

static void xor_test_reset_generic (void)
{
  int i;

  xor_test_reset_core ();
  for (i = 0; i < XOR_TEST_NGENERIC; i++) {
    xor_test_generic[i]->next = NULL;
    xor_test_generic[i]->speed = 0;
  }
}

/* The generic template xor_gen () currently dispatches to; NULL if none. */
static struct xor_block_template *xor_test_generic_selected (void)
{
  int i;

  for (i = 0; i < XOR_TEST_NGENERIC; i++)
    if (xor_shim_sc_xor_gen_impl == xor_test_generic[i]->xor_gen)
      return xor_test_generic[i];
  return NULL;
}

#endif /* XOR_TEST_GENERIC_IMPLS */

/* ================================================================== */
#ifdef XOR_TEST_ARCH_HOOK

#define XOR_TEST_NTMPL      6
#define XOR_TEST_MAX_FORCE  3
#define XOR_TEST_MAX_OPS    (XOR_TEST_NTMPL + XOR_TEST_MAX_FORCE)

/* ---- mock templates ---- */

struct xor_test_stat {
  unsigned long calls;          /* times this template's xor_gen was called */
  u64           src_bytes;      /* sum of src_cnt * bytes over those calls */
  void         *last_dest;
  void        **last_srcs;
  unsigned int  last_src_cnt;
  unsigned int  last_bytes;
};

static struct xor_test_stat xor_test_stat[XOR_TEST_NTMPL];

/* ns one benchmark of the template takes on the mock clock (0: the clock
** does not advance while it runs). */
static u64 xor_test_cost[XOR_TEST_NTMPL];

/* What every mock template does.  It first holds its caller to xor_gen ()'s
** documented contract (xor-core.c:19-33), which a real template relies on
** (the generic ones are do-while loops over 64-byte lines through __restrict
** pointers), then XORs for real, so that ASan checks every buffer is really
** `bytes` long: in full on its first call, first and last byte after that
** (the benchmark calls it 800 times). */
static void xor_test_tmpl_called (int i, void *dest, void **srcs, unsigned int src_cnt,
                                  unsigned int bytes)
{
  struct xor_test_stat *st = &xor_test_stat[i];
  unsigned char        *d = dest;
  unsigned int          j;
  size_t                off;

  if (src_cnt == 0)
    xor_shim_die ("a template was called with src_cnt == 0");
  if (bytes == 0 || (bytes & 511))
    xor_shim_die ("a template was called with bytes not a non-zero multiple of 512");
  if ((uintptr_t) dest & 63)
    xor_shim_die ("a template was called with dest not 64-byte aligned");
  for (j = 0; j < src_cnt; j++) {
    uintptr_t s = (uintptr_t) srcs[j];
    uintptr_t t = (uintptr_t) dest;

    if (s & 63)
      xor_shim_die ("a template was called with a source not 64-byte aligned");
    if (s < t + bytes && t < s + bytes)
      xor_shim_die ("a template was called with a source overlapping dest");
  }

  xor_shim_charge (xor_test_cost[i]);

  for (j = 0; j < src_cnt; j++) {
    const unsigned char *s = srcs[j];

    if (st->calls == 0) {
      for (off = 0; off < bytes; off++)
        d[off] ^= s[off];
    } else {
      d[0] ^= s[0];
      d[bytes - 1] ^= s[bytes - 1];
    }
  }

  st->calls++;
  st->src_bytes += (u64) src_cnt * bytes;
  st->last_dest = dest;
  st->last_srcs = srcs;
  st->last_src_cnt = src_cnt;
  st->last_bytes = bytes;
}

#define XOR_TEST_DEFINE_TMPL(i) \
  static void xor_test_gen_##i (void *dest, void **srcs, unsigned int src_cnt, \
                                unsigned int bytes) \
  { \
    xor_test_tmpl_called ((i), dest, srcs, src_cnt, bytes); \
  }

XOR_TEST_DEFINE_TMPL (0)
XOR_TEST_DEFINE_TMPL (1)
XOR_TEST_DEFINE_TMPL (2)
XOR_TEST_DEFINE_TMPL (3)
XOR_TEST_DEFINE_TMPL (4)
XOR_TEST_DEFINE_TMPL (5)

static struct xor_block_template xor_test_tmpl[XOR_TEST_NTMPL] = {
  { .name = "mock0", .xor_gen = xor_test_gen_0 },
  { .name = "mock1", .xor_gen = xor_test_gen_1 },
  { .name = "mock2", .xor_gen = xor_test_gen_2 },
  { .name = "mock3", .xor_gen = xor_test_gen_3 },
  { .name = "mock4", .xor_gen = xor_test_gen_4 },
  { .name = "mock5", .xor_gen = xor_test_gen_5 },
};

/* ---- what the "architecture" does in arch_xor_init () ---- */

enum { XOR_TEST_REGISTER, XOR_TEST_FORCE };

struct xor_test_op {
  int kind;
  int tmpl;
};

static struct xor_test_op xor_test_ops[XOR_TEST_MAX_OPS];
static int                xor_test_n_ops;
static int                xor_test_arch_init_calls;

/* The model's view of the drawn operations. */
static int xor_test_registered[XOR_TEST_NTMPL];
static int xor_test_n_registered;
static int xor_test_last_forced;          /* -1: nothing was forced */

static void xor_test_arch_init (void)
{
  int i;

  xor_test_arch_init_calls++;
  for (i = 0; i < xor_test_n_ops; i++) {
    struct xor_block_template *t = &xor_test_tmpl[xor_test_ops[i].tmpl];

    if (xor_test_ops[i].kind == XOR_TEST_REGISTER)
      xor_register (t);
    else
      xor_force (t);
  }
}

static void xor_test_reset_mock (void)
{
  int i;

  xor_test_reset_core ();
  for (i = 0; i < XOR_TEST_NTMPL; i++) {
    xor_test_tmpl[i].next = NULL;
    xor_test_tmpl[i].speed = 0;
    xor_test_cost[i] = 0;
    xor_test_registered[i] = 0;
  }
  memset (xor_test_stat, 0, sizeof (xor_test_stat));
  xor_test_n_ops = 0;
  xor_test_arch_init_calls = 0;
  xor_test_n_registered = 0;
  xor_test_last_forced = -1;
}

/* Draw arch_xor_init ()'s behaviour: n_reg registrations of distinct
** templates and n_force forcings, interleaved in a drawn order.
**
** Each template is registered at most once: xor_register () links the
** template itself into a list, and every architecture hook in the tree
** registers each of its templates once (lib/raid/xor/ * /xor_arch.h).  A
** forced template may or may not be registered too (alpha and x86 force
** without registering; nothing forbids both). */
static void xor_test_draw_ops (hegel_testcase *tc, int min_reg, int max_reg,
                               int min_force, int max_force)
{
  int pool[XOR_TEST_NTMPL];
  int n_pool = XOR_TEST_NTMPL;
  int n_reg = hegel_draw_int (tc, min_reg, max_reg);
  int n_force = hegel_draw_int (tc, min_force, max_force);
  int i;

  for (i = 0; i < XOR_TEST_NTMPL; i++)
    pool[i] = i;

  while (n_reg > 0 || n_force > 0) {
    int force;

    if (n_reg == 0)
      force = 1;
    else if (n_force == 0)
      force = 0;
    else
      force = hegel_draw_bool (tc);

    if (force) {
      int t = hegel_draw_int (tc, 0, XOR_TEST_NTMPL - 1);

      xor_test_ops[xor_test_n_ops++] = (struct xor_test_op) { XOR_TEST_FORCE, t };
      xor_test_last_forced = t;
      n_force--;
    } else {
      int k = hegel_draw_int (tc, 0, n_pool - 1);
      int t = pool[k];

      pool[k] = pool[--n_pool];
      xor_test_ops[xor_test_n_ops++] = (struct xor_test_op) { XOR_TEST_REGISTER, t };
      xor_test_registered[t] = 1;
      xor_test_n_registered++;
      n_reg--;
    }
  }
}

/* Draw what each template's benchmark takes on the clock.
**
** The benchmark XORs 800 * 4 * 4096 bytes of source (13.1 MB).  1 us for
** that is ~13 TB/s, far above any hardware, and 10 s is ~1 MB/s: the range
** drawn covers every machine with room to spare.  Exactly 0 (the clock did
** not advance: a tick-based clocksource) is the case xor-core.c:92 clamps
** to 1 ns; it is drawn only when the test asks for it.  A tie with the
** previous template is drawn on purpose. */
#define XOR_TEST_COST_MIN  1000ULL
#define XOR_TEST_COST_MAX  10000000000ULL

static void xor_test_draw_costs (hegel_testcase *tc, int allow_zero)
{
  int i;

  for (i = 0; i < XOR_TEST_NTMPL; i++) {
    int kind = hegel_draw_int (tc, 0, allow_zero ? 3 : 2);

    if (kind == 3)
      xor_test_cost[i] = 0;
    else if (kind == 2 && i > 0)
      xor_test_cost[i] = xor_test_cost[i - 1];
    else
      xor_test_cost[i] = hegel_draw_u64 (tc, XOR_TEST_COST_MIN, XOR_TEST_COST_MAX);
  }
}

/* Put the drawn setup in the counterexample report. */
static void xor_test_note_setup (hegel_testcase *tc)
{
  char   buf[1024];
  size_t len = 0;
  int    i;

  len += (size_t) snprintf (buf + len, sizeof (buf) - len, "arch_xor_init:");
  for (i = 0; i < xor_test_n_ops && len < sizeof (buf) - 64; i++)
    len += (size_t) snprintf (buf + len, sizeof (buf) - len, " %s(mock%d)",
                              xor_test_ops[i].kind == XOR_TEST_REGISTER ? "register" : "force",
                              xor_test_ops[i].tmpl);
  len += (size_t) snprintf (buf + len, sizeof (buf) - len, "; benchmark ns:");
  for (i = 0; i < XOR_TEST_NTMPL && len < sizeof (buf) - 64; i++)
    len += (size_t) snprintf (buf + len, sizeof (buf) - len, " mock%d=%llu", i, xor_test_cost[i]);
  hegel_note (tc, buf);
}

static unsigned long xor_test_total_calls (void)
{
  unsigned long n = 0;
  int           i;

  for (i = 0; i < XOR_TEST_NTMPL; i++)
    n += xor_test_stat[i].calls;
  return n;
}

/* ---- observing the dispatch ---- */

static _Alignas (64) unsigned char xor_test_probe_dest[512];
static _Alignas (64) unsigned char xor_test_probe_src[2][512];
static void *xor_test_probe_srcs[2];

/* One xor_gen () call on valid input (two 512-byte sources, 64-byte aligned,
** process context).  Returns the mock template that served it; fails the
** case unless exactly one template was called, once, with xor_gen ()'s own
** arguments. */
static int xor_test_probe (void)
{
  unsigned long before[XOR_TEST_NTMPL];
  int           hit = -1;
  int           i;

  xor_test_probe_srcs[0] = xor_test_probe_src[0];
  xor_test_probe_srcs[1] = xor_test_probe_src[1];
  for (i = 0; i < XOR_TEST_NTMPL; i++)
    before[i] = xor_test_stat[i].calls;

  xor_gen (xor_test_probe_dest, xor_test_probe_srcs, 2, 512);

  for (i = 0; i < XOR_TEST_NTMPL; i++) {
    unsigned long n = xor_test_stat[i].calls - before[i];

    if (n == 0)
      continue;
    HEGEL_ASSERT (n == 1 && hit < 0,
                  "one xor_gen() call ran mock%d %lu time(s), after mock%d", i, n, hit);
    hit = i;
  }
  HEGEL_ASSERT (hit >= 0, "xor_gen() ran none of the templates");
  HEGEL_ASSERT (xor_test_stat[hit].last_dest == (void *) xor_test_probe_dest
                && xor_test_stat[hit].last_srcs == xor_test_probe_srcs
                && xor_test_stat[hit].last_src_cnt == 2
                && xor_test_stat[hit].last_bytes == 512,
                "xor_gen() did not pass its arguments unchanged to mock%d", hit);
  return hit;
}

/* ---- the model of "speed" ----
**
** xor-core.c:95: "bytes/ns == GB/s, multiply by 1000 to get MB/s".  The
** model takes the bytes from what the template was really asked to XOR
** during its benchmark (counted by the mock, not copied from the kernel's
** constants) and the nanoseconds from the clock the test scripted, 0
** counting as 1 as in the kernel's clamp, and divides in 128 bits. */
static u64 xor_test_model_mbps (u64 bench_src_bytes, u64 ns)
{
  if (ns == 0)
    ns = 1;
  return (u64) ((unsigned __int128) bench_src_bytes * 1000 / ns);
}

/* ---- what a successful calibration promises ---- */

struct xor_test_counters {
  unsigned long calls[XOR_TEST_NTMPL];
  u64           src_bytes[XOR_TEST_NTMPL];
};

static void xor_test_counters_get (struct xor_test_counters *c)
{
  int i;

  for (i = 0; i < XOR_TEST_NTMPL; i++) {
    c->calls[i] = xor_test_stat[i].calls;
    c->src_bytes[i] = xor_test_stat[i].src_bytes;
  }
}

/* To be called right after a calibration that returned 0, with the counters
** taken right before it.  xor-core.c:52-54: "Registered implementations will
** be measured by a trivial benchmark, and the fastest one is chosen".
** Checks: every registered template was benchmarked and no other was; the
** template xor_gen () now runs is a registered one; no registered template
** measured more MB/s than it (equal MB/s is a tie the kernel may break
** either way).  Returns the chosen template. */
static int xor_test_check_calibrated (const struct xor_test_counters *pre)
{
  u64 mbps[XOR_TEST_NTMPL];
  int chosen;
  int i;

  for (i = 0; i < XOR_TEST_NTMPL; i++) {
    unsigned long n = xor_test_stat[i].calls - pre->calls[i];

    if (xor_test_registered[i])
      HEGEL_ASSERT (n > 0, "mock%d was registered but calibration never ran it", i);
    else
      HEGEL_ASSERT (n == 0, "calibration ran mock%d %lu time(s), which was never registered",
                    i, n);
    mbps[i] = xor_test_model_mbps (xor_test_stat[i].src_bytes - pre->src_bytes[i],
                                   xor_test_cost[i]);
  }

  chosen = xor_test_probe ();
  HEGEL_ASSERT (xor_test_registered[chosen],
                "after calibration xor_gen() runs mock%d, which was never registered", chosen);
  for (i = 0; i < XOR_TEST_NTMPL; i++)
    if (xor_test_registered[i])
      HEGEL_ASSERT (mbps[i] <= mbps[chosen],
                    "xor_gen() runs mock%d (%llu MB/s in its benchmark) although mock%d "
                    "measured %llu MB/s", chosen, mbps[chosen], i, mbps[i]);
  return chosen;
}

#endif /* XOR_TEST_ARCH_HOOK */

#endif /* XOR_TEST_COMMON_H */
