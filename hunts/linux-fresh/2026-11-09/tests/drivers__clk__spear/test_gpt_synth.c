/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* GPT synthesizer (clk-gpt-synth.c): for any table of (mscale 12-bit,
** nscale 4-bit) pairs (DOC: Fout = Fin / (2^(N+1) * (M+1))), parent rate and
** requested rate: set_rate then recalc_rate gives what determine_rate
** promised, the result is Fin / (2^(N+1) * (M+1)) of the chosen entry, bits
** outside the M/N fields are kept. */
#include "spear_fw.h"

static DEFINE_SPINLOCK (test_lock);
static u32 synth_reg;

static void test_gpt (hegel_testcase *tc)
{
  fw_reset ();
  int n = hegel_draw_int (tc, 1, 12);
  struct gpt_rate_tbl *t = hegel_alloc (tc, n * sizeof *t);
  for (int i = 0; i < n; i++) {
    t[i].mscale = (u16) hegel_draw_int (tc, 0, 0xFFF);
    t[i].nscale = (u16) hegel_draw_int (tc, 0, 0xF);
  }
  unsigned long prate = (unsigned long) hegel_draw_i64 (tc, 0, 1500000000);
  unsigned long drate = (unsigned long) hegel_draw_i64 (tc, 0, 1500000000);
  synth_reg = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  char note[128];
  snprintf (note, sizeof note, "n=%d prate=%lu drate=%lu reg=0x%x", n, prate, drate, synth_reg);
  hegel_note (tc, note);

  fw_fixed_parent (prate);
  struct clk *c = clk_register_gpt ("gpt_syn_clk", "fw_parent_clk", 0, &synth_reg, t,
                                    (u8) n, &test_lock);
  HEGEL_ASSERT (!IS_ERR_OR_NULL (c), "clk_register_gpt failed");

  u32 fields = 0xFFFu | (0xFu << 12);
  u32 before = synth_reg;
  unsigned long bp = prate;
  unsigned long want = fw_determine (c, drate, &bp);
  c->ops->set_rate (c->hw, drate, prate);
  unsigned long got = c->ops->recalc_rate (c->hw, prate);
  HEGEL_ASSERT (got == want, "determine_rate promised %lu, hardware runs at %lu", want, got);
  HEGEL_ASSERT ((synth_reg & ~fields) == (before & ~fields),
                "bits outside M/N changed: 0x%x -> 0x%x", before, synth_reg);
  u32 m = synth_reg & 0xFFF, nn = (synth_reg >> 12) & 0xF;
  unsigned long doc = prate / ((1UL << (nn + 1)) * (m + 1));
  HEGEL_ASSERT (got == doc, "recalc %lu, documented formula %lu (M=%u N=%u)", got, doc, m, nn);
  int found = 0;
  for (int i = 0; i < n; i++)
    if (t[i].mscale == m && t[i].nscale == nn)
      found = 1;
  HEGEL_ASSERT (found, "programmed M=%u N=%u is not a table entry", m, nn);
}

int main (void)
{
  hegel_run_test_n (test_gpt, 1000);
  return 0;
}
