/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* cpu_cache_init (arch/loongarch/mm/cache.c): boundary test of the
** geometry decode over the whole width of each CPUCFG17.. field.
**
** asm/loongarch.h gives the fields as WAYS = bits 15:0 (ways - 1),
** SETS = bits 23:16 (log2 sets), LSIZE = bits 30:24 (log2 line size).
** struct cache_desc stores ways and linesz in unsigned char and sets in
** unsigned short, and the decode computes 1 << field in int.
**
** Property: whenever the decoded value fits the field's storage type, the
** descriptor holds it exactly; when it doesn't fit, the descriptor must not
** silently hold a different nonzero value (e.g. ways=257 stored as 1, or a
** 256-byte line stored as linesz=0, which later loops in flush_cache_leaf
** use as a stride).  Separate asserts per field so each shrinks alone.
**
** Expected: green for realistic hardware; red where the field width
** exceeds the storage type.  Whether real hardware can report such values
** is the open question; the test documents the silent truncation. */
#include "cache_common.h"

static void test_geometry (hegel_testcase *tc)
{
  reset_cpu ();
  fake_cfg16 = CPUCFG16_L1_IUPRE;      /* exactly one leaf: L1 I */
  unsigned wf = (unsigned) hegel_draw_int (tc, 0, 0xffff);
  /* sets/line-size exponents: keep the shift defined in int (< 31) so the
  ** test measures truncation, not UB. */
  unsigned sf = (unsigned) hegel_draw_int (tc, 0, 30);
  unsigned lf = (unsigned) hegel_draw_int (tc, 0, 30);
  fake_leafcfg[0] = wf | (sf << 16) | (lf << 24);

  char note[96];
  snprintf (note, sizeof note, "ways-1=%u log2sets=%u log2line=%u", wf, sf, lf);
  hegel_note (tc, note);

  cpu_cache_init ();
  struct cache_desc *c = &cpu_data[0].cache_leaves[0];
  unsigned long want_ways = wf + 1UL, want_sets = 1UL << sf, want_line = 1UL << lf;

  HEGEL_ASSERT (c->ways == want_ways,
                "ways field %lu decoded as %u (unsigned char storage)", want_ways, c->ways);
  HEGEL_ASSERT (c->sets == want_sets,
                "sets field %lu decoded as %u (unsigned short storage)", want_sets, c->sets);
  HEGEL_ASSERT (c->linesz == want_line,
                "line size %lu decoded as %u (unsigned char storage)", want_line, c->linesz);
}

int main (void)
{
  hegel_run_test_n (test_geometry, 500);
  return 0;
}
