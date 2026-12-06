/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Pulls the arm64 pauth selftest (pac.c) into a test translation unit on any
** host.  pac.c is compiled straight from the kernel checkout; only its
** helper.c (arm64 inline asm: paciza/pacizb/pacdza/pacdzb/pacga) and
** pac_corruptor.S are replaced, by the deterministic software stand-ins
** below.  pac.c's own kselftest main() is renamed so the hegel test supplies
** main().  Include this header exactly once, first, in each test file. */
#ifndef PAUTH_WRAP_H
#define PAUTH_WRAP_H

#define _GNU_SOURCE

#include <stdint.h>
#include <stddef.h>
#include <sys/auxv.h>

/* arm64 hwcap bits (arch/arm64 uapi asm/hwcap.h); absent from other hosts'
** <sys/auxv.h>.  Only referenced by pac.c's TEST bodies, never run here. */
#ifndef HWCAP_PACA
#define HWCAP_PACA (1UL << 30)
#endif
#ifndef HWCAP_PACG
#define HWCAP_PACG (1UL << 31)
#endif

#include "hegel_c.h"

#define main pauth_kselftest_main
#include "tools/testing/selftests/arm64/pauth/pac.c"
#undef main

/* ---- software stand-ins for helper.c ----
** A sign operation inserts a key-dependent tag into the PAC field
** (PAC_MASK, bits 48..54) and leaves every other bit alone, like the
** hardware with TBI on.  The keys are fixed per key name, so signing the
** same value twice with the same key gives the same result (what
** context_switch_keep_keys relies on). */
static uint64_t pauth_soft_mix (uint64_t x)
{
  x ^= x >> 33;
  x *= 0xff51afd7ed558ccdULL;
  x ^= x >> 33;
  x *= 0xc4ceb9fe1a85ec53ULL;
  x ^= x >> 33;
  return x;
}

static size_t pauth_soft_sign (unsigned key, size_t ptr)
{
  uint64_t h = pauth_soft_mix ((uint64_t) ptr ^ (0x9e3779b97f4a7c15ULL * (key + 1)));
  return (ptr & ~(size_t) PAC_MASK) | ((size_t) h & (size_t) PAC_MASK);
}

size_t keyia_sign (size_t ptr) { return pauth_soft_sign (0, ptr); }
size_t keyib_sign (size_t ptr) { return pauth_soft_sign (1, ptr); }
size_t keyda_sign (size_t ptr) { return pauth_soft_sign (2, ptr); }
size_t keydb_sign (size_t ptr) { return pauth_soft_sign (3, ptr); }

size_t keyg_sign (size_t ptr)
{
  /* pacga: the result is in the upper 32 bits, the lower 32 are zero */
  uint64_t h = pauth_soft_mix ((uint64_t) ptr ^ 0x5851f42d4c957f2dULL);
  return (size_t) (h & 0xffffffff00000000ULL);
}

void pac_corruptor (void) { }

/* ---- generator ----
** One signed value: arbitrary bits outside the PAC field, and a 7-bit PAC
** tag taken from a small pool so tags of different keys collide often. */
static size_t pauth_draw_signed (hegel_testcase *tc, const unsigned *pool, int npool)
{
  int idx = hegel_draw_int (tc, 0, npool - 1);
  uint64_t rest = hegel_draw_u64 (tc, 0, UINT64_MAX);
  return (size_t) ((rest & ~(uint64_t) PAC_MASK) | ((uint64_t) pool[idx] << 48));
}

/* Fill all five fields.  Returns nothing; the pool size is drawn first. */
static void pauth_draw_signatures (hegel_testcase *tc, struct signatures *s)
{
  unsigned pool[5];
  int npool = hegel_draw_int (tc, 1, 5);
  for (int i = 0; i < npool; i++)
    pool[i] = (unsigned) hegel_draw_int (tc, 0, 127);
  hegel_start_span (tc, HEGEL_SPAN_TUPLE);
  s->keyia = pauth_draw_signed (tc, pool, npool);
  s->keyib = pauth_draw_signed (tc, pool, npool);
  s->keyda = pauth_draw_signed (tc, pool, npool);
  s->keydb = pauth_draw_signed (tc, pool, npool);
  s->keyg  = pauth_draw_signed (tc, pool, npool);
  hegel_stop_span (tc, 0);
}

/* Oracle: the number of unordered pairs (i < j) among the first nkeys
** fields (order ia, ib, da, db, g) whose PAC fields are equal. */
static int pauth_model_pairs (const struct signatures *s, int nkeys)
{
  size_t v[5] = { s->keyia, s->keyib, s->keyda, s->keydb, s->keyg };
  int same = 0;
  for (int i = 0; i < nkeys; i++)
    for (int j = i + 1; j < nkeys; j++)
      same += (v[i] & PAC_MASK) == (v[j] & PAC_MASK);
  return same;
}

#endif /* PAUTH_WRAP_H */
