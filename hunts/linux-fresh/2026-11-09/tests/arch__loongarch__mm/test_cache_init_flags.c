/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* cpu_cache_init (arch/loongarch/mm/cache.c) against a model of the
** CPUCFG16 cache-presence word, whose layout asm/loongarch.h documents bit
** by bit (CPUCFG16_L2_IUPRE .. CPUCFG16_L3_DINCL).
**
** Property: for every CPUCFG16 value, the leaves cpu_cache_init records
** are exactly the present caches, in order L1 I/U, L1 D, L2 I/U, L2 D,
** L3 I/U, L3 D, each with the right type and level; L1 leaves are private;
** an L2/L3 instruction/unified leaf is private/inclusive iff its IUPRIV /
** IUINCL bit is set, and an L2/L3 data leaf iff its DPRIV / DINCL bit is
** set.  Geometry is checked too (ways, sets, line size, read from the
** right CPUCFG17+leaf word).
**
** Suspect: populate_cache_properties() tests LXIUPRIV / LXIUINCL for every
** level >= 2 leaf, including the data leaf; LXDPRIV / LXDINCL are defined
** but never used.  The data-leaf flag assertion below has its own line so
** it shrinks as its own bug. */
#include "cache_common.h"

static void test_cache_init_flags (hegel_testcase *tc)
{
  reset_cpu ();
  /* Bits 0..16 are the documented L1..L3 fields; above them, garbage the
  ** loop must ignore once the shifted word reaches level CACHE_LEVEL_MAX. */
  fake_cfg16 = (unsigned int) hegel_draw_int (tc, 0, (1 << 17) - 1);
  if (hegel_draw_bool (tc))
    fake_cfg16 |= (unsigned int) hegel_draw_int (tc, 0, 0x7fff) << 17;

  unsigned ways[CACHE_LEAVES_MAX], sets[CACHE_LEAVES_MAX], linesz[CACHE_LEAVES_MAX];
  for (int i = 0; i < CACHE_LEAVES_MAX; i++)
    fake_leafcfg[i] = draw_leaf_cfg (tc, &ways[i], &sets[i], &linesz[i]);

  char note[96];
  snprintf (note, sizeof note, "cfg16=0x%x", fake_cfg16);
  hegel_note (tc, note);

  cpu_cache_init ();

  struct exp_leaf exp[CACHE_LEAVES_MAX + 2];
  int n = expected_leaves (fake_cfg16, exp);

  HEGEL_ASSERT (fake_bad_read == 0, "read unexpected CPUCFG word 0x%x", fake_bad_read);
  HEGEL_ASSERT (cpu_data[0].cache_leaves_present == n,
                "cache_leaves_present=%d, expected %d", cpu_data[0].cache_leaves_present, n);
  for (int i = 0; i < n; i++) {
    struct cache_desc *c = &cpu_data[0].cache_leaves[i];
    HEGEL_ASSERT (c->type == exp[i].type, "leaf %d type %u, expected %u", i, c->type,
                  exp[i].type);
    HEGEL_ASSERT (c->level == exp[i].level, "leaf %d level %u, expected %u", i, c->level,
                  exp[i].level);
    HEGEL_ASSERT (c->ways == ways[i] && c->sets == sets[i] && c->linesz == linesz[i],
                  "leaf %d geometry %u/%u/%u, expected %u/%u/%u (CPUCFG17+%d)", i, c->ways,
                  c->sets, c->linesz, ways[i], sets[i], linesz[i], i);
    if (exp[i].type != CACHE_TYPE_DATA || exp[i].level == 1)
      HEGEL_ASSERT (c->flags == exp[i].flags, "leaf %d (I/U, L%u) flags 0x%x, expected 0x%x",
                    i, c->level, c->flags, exp[i].flags);
    else
      HEGEL_ASSERT (c->flags == exp[i].flags,
                    "leaf %d (data, L%u) flags 0x%x, expected 0x%x from DPRIV/DINCL", i,
                    c->level, c->flags, exp[i].flags);
  }
  for (int i = n; i < CACHE_LEAVES_MAX; i++)
    HEGEL_ASSERT (cpu_data[0].cache_leaves[i].flags == 0, "leaf %d beyond count written", i);
}

int main (void)
{
  hegel_run_test_n (test_cache_init_flags, 1000);
  return 0;
}
