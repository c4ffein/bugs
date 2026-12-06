/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Fractional synthesizer (clk-frac-synth.c): for any table of 17-bit
** division factors (DOC: "div is 17 bits", Fout = Fin / (2 * div)), parent
** rate and requested rate: set_rate then recalc_rate gives what
** determine_rate promised; bits above the 17-bit field are kept; with an
** ascending-rate table (descending div) determine_rate returns the largest
** achievable rate <= drate (or the smallest one). */
#include "spear_fw.h"

static DEFINE_SPINLOCK (test_lock);
static u32 synth_reg;

static void test_frac (hegel_testcase *tc)
{
  fw_reset ();
  int n = hegel_draw_int (tc, 1, 12);
  bool sorted = hegel_draw_bool (tc);
  struct frac_rate_tbl *t = hegel_alloc (tc, n * sizeof *t);
  u32 d = 0x1FFFF;
  for (int i = 0; i < n; i++) {
    if (sorted) {
      /* descending div = ascending rate */
      u32 step = (u32) hegel_draw_int (tc, 0, (int) (d > (u32) (n - i) ? d / (u32) (n - i) : 0));
      d = d > step ? d - step : 1;
      if (d == 0)
        d = 1;
      t[i].div = d;
    } else {
      t[i].div = (u32) hegel_draw_int (tc, 1, 0x1FFFF);
    }
  }
  unsigned long prate = (unsigned long) hegel_draw_i64 (tc, 0, 1500000000);
  unsigned long drate = (unsigned long) hegel_draw_i64 (tc, 0, 1500000000);
  synth_reg = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  char note[128];
  snprintf (note, sizeof note, "n=%d sorted=%d prate=%lu drate=%lu reg=0x%x", n, sorted,
            prate, drate, synth_reg);
  hegel_note (tc, note);

  fw_fixed_parent (prate);
  struct clk *c = clk_register_frac ("frac_syn_clk", "fw_parent_clk", 0, &synth_reg, t,
                                     (u8) n, &test_lock);
  HEGEL_ASSERT (!IS_ERR_OR_NULL (c), "clk_register_frac failed");

  u32 before = synth_reg;
  unsigned long bp = prate;
  unsigned long want = fw_determine (c, drate, &bp);
  c->ops->set_rate (c->hw, drate, prate);
  unsigned long got = c->ops->recalc_rate (c->hw, prate);
  HEGEL_ASSERT (got == want, "determine_rate promised %lu, hardware runs at %lu", want, got);
  HEGEL_ASSERT ((synth_reg & ~0x1FFFFu) == (before & ~0x1FFFFu),
                "bits above the div field changed: 0x%x -> 0x%x", before, synth_reg);

  if (sorted) {
    unsigned long best = frac_calc_rate (c->hw, prate, 0);
    for (int i = 0; i < n; i++) {
      unsigned long r = frac_calc_rate (c->hw, prate, i);
      if (r <= drate)
        best = r;
    }
    HEGEL_ASSERT (want == best, "determine_rate %lu, best table rate %lu", want, best);
  }
}

int main (void)
{
  hegel_run_test_n (test_frac, 1000);
  return 0;
}
