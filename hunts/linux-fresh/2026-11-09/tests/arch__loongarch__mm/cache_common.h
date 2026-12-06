/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared harness for the cache.c tests: compiles arch/loongarch/mm/cache.c
** in this translation unit and supplies its hardware doubles. */
#ifndef H26_LA_CACHE_COMMON_H
#define H26_LA_CACHE_COMMON_H

#include "prelude_cache.h"
#include "arch/loongarch/mm/cache.c"

struct cpuinfo_loongarch cpu_data[1];
struct loongson_system_configuration loongson_sysconf;

/* Fake CPUCFG: word 0x10 is the cache-presence word, 0x11.. one
** descriptor word per leaf. */
static unsigned int fake_cfg16;
static unsigned int fake_leafcfg[CACHE_LEAVES_MAX];
static int fake_bad_read;

unsigned int __cpucfg (unsigned int reg)
{
  if (reg == LOONGARCH_CPUCFG16)
    return fake_cfg16;
  if (reg >= LOONGARCH_CPUCFG17 && reg < LOONGARCH_CPUCFG17 + CACHE_LEAVES_MAX)
    return fake_leafcfg[reg - LOONGARCH_CPUCFG17];
  fake_bad_read = (int) reg;
  return 0;
}

void set_merr_handler (unsigned long offset, void *addr, unsigned long len) { }

/* flush_cache_line recorder */
struct flush_call { int leaf; unsigned long addr; };
static struct flush_call *flush_log;
static size_t flush_n, flush_cap;

void flush_cache_line (int leaf, unsigned long addr)
{
  if (flush_n < flush_cap)
    flush_log[flush_n] = (struct flush_call) { leaf, addr };
  flush_n++;
}

static void reset_cpu (void)
{
  memset (cpu_data, 0, sizeof cpu_data);
  fake_bad_read = 0;
  flush_n = 0;
}

/* Expected leaf, computed from the CPUCFG16 layout documented by the
** CPUCFG16_L{1,2,3}_* names in asm/loongarch.h. */
struct exp_leaf { unsigned char type, level, flags; };

static int expected_leaves (unsigned int cfg16, struct exp_leaf *out)
{
  int n = 0;
  if (cfg16 & CPUCFG16_L1_IUPRE)
    out[n++] = (struct exp_leaf) {
      (cfg16 & CPUCFG16_L1_IUUNIFY) ? CACHE_TYPE_UNIFIED : CACHE_TYPE_INST, 1,
      CACHE_PRESENT | CACHE_PRIVATE };
  if (cfg16 & CPUCFG16_L1_DPRE)
    out[n++] = (struct exp_leaf) { CACHE_TYPE_DATA, 1, CACHE_PRESENT | CACHE_PRIVATE };
  for (int level = 2; level <= CACHE_LEVEL_MAX; level++) {
    int b = 3 + 7 * (level - 2);   /* L2 at bit 3, L3 at bit 10 */
    unsigned int f = cfg16 >> b;
    if (f & 1) {                 /* IUPRE */
      unsigned char fl = CACHE_PRESENT;
      if (f & 4) fl |= CACHE_PRIVATE;    /* IUPRIV */
      if (f & 8) fl |= CACHE_INCLUSIVE;  /* IUINCL */
      out[n++] = (struct exp_leaf) {
        (f & 2) ? CACHE_TYPE_UNIFIED : CACHE_TYPE_INST, (unsigned char) level, fl };
    }
    if (f & 16) {                /* DPRE */
      unsigned char fl = CACHE_PRESENT;
      if (f & 32) fl |= CACHE_PRIVATE;   /* DPRIV */
      if (f & 64) fl |= CACHE_INCLUSIVE; /* DINCL */
      out[n++] = (struct exp_leaf) { CACHE_TYPE_DATA, (unsigned char) level, fl };
    }
  }
  return n;
}

/* A leaf descriptor word with realistic geometry: ways <= 16, sets <= 64,
** 16 <= line size <= 128 (so ways <= line size). */
static unsigned int draw_leaf_cfg (hegel_testcase *tc, unsigned *ways, unsigned *sets,
                                   unsigned *linesz)
{
  unsigned w = (unsigned) hegel_draw_int (tc, 0, 15);
  unsigned s = (unsigned) hegel_draw_int (tc, 0, 6);
  unsigned l = (unsigned) hegel_draw_int (tc, 4, 7);
  unsigned top = hegel_draw_bool (tc) ? 0x80000000u : 0;   /* bit 31 is outside every field */
  *ways = w + 1;
  *sets = 1u << s;
  *linesz = 1u << l;
  return w | (s << 16) | (l << 24) | top;
}

#endif
