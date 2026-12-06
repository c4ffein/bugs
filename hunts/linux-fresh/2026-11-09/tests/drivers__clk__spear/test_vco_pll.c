/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* VCO-PLL pair (clk-vco-pll.c).  One table configures both: the vco gets
** mode/m/n, the pll gets p, and pll_rate = vco_rate / 2^p.  Tables are random
** but kept in ascending order of pll rate (the order every SPEAr table
** documents), with m within the field of its mode.
**
**  (1) vco: set_rate(drate) then recalc_rate() == determine_rate(drate), for
**      parent rates that are multiples of 10 kHz (the SPEAr oscillators are);
**  (2) the same for any parent rate: calc_rate computes (2 * Fin / 10000) * m
**      while recalc_rate computes (Fin / 10000) * 2 * m, so they can differ;
**  (3) pll: set_rate programs the p of the table entry that the pll's own
**      round-rate picks for that rate (clk_pll_round_rate_index);
**  (4) end to end, as the clock framework sets a CLK_SET_RATE_PARENT pll:
**      determine on the pll, determine on the vco at the pll's
**      best_parent_rate, set the vco, set the pll; the pll then runs at the
**      rate determine_rate promised. */
#include "spear_fw.h"

static DEFINE_SPINLOCK (test_lock);
static u32 mode_reg, cfg_reg;

static struct clk *vco_c, *pll_c;

static struct pll_rate_tbl *draw_table (hegel_testcase *tc, int n, unsigned long osc)
{
  struct pll_rate_tbl *t = hegel_alloc (tc, n * sizeof *t);
  for (int i = 0; i < n; i++) {
    t[i].mode = (u8) hegel_draw_int (tc, 0, 1);
    t[i].m = (u16) hegel_draw_int (tc, 1, t[i].mode ? 0xFFFF : 0xFF);
    t[i].n = (u8) hegel_draw_int (tc, 1, 0xFF);
    t[i].p = (u8) hegel_draw_int (tc, 0, 7);
  }
  /* insertion sort by pll rate */
  for (int i = 1; i < n; i++) {
    for (int j = i; j > 0; j--) {
      unsigned long a, b;
      pll_calc_rate (t, osc, j - 1, &a);
      pll_calc_rate (t, osc, j, &b);
      if (a <= b)
        break;
      struct pll_rate_tbl tmp = t[j];
      t[j] = t[j - 1];
      t[j - 1] = tmp;
    }
  }
  return t;
}

static void setup (hegel_testcase *tc, unsigned long osc, int *np, struct pll_rate_tbl **tp)
{
  fw_reset ();
  int n = hegel_draw_int (tc, 1, 10);
  struct pll_rate_tbl *t = draw_table (tc, n, osc);
  mode_reg = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  cfg_reg = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  fw_fixed_parent (osc);
  struct clk *pll = NULL;
  vco_c = clk_register_vco_pll ("vco_clk", "pll_clk", NULL, "fw_parent_clk", 0,
                                &mode_reg, &cfg_reg, t, (u8) n, &test_lock, &pll, NULL);
  pll_c = pll;
  HEGEL_ASSERT (!IS_ERR_OR_NULL (vco_c) && !IS_ERR_OR_NULL (pll_c), "registration failed");
  *np = n;
  *tp = t;
}

static void test_vco_roundtrip (hegel_testcase *tc)
{
  bool round_osc = hegel_draw_bool (tc);
  unsigned long osc = round_osc ? 10000UL * (unsigned long) hegel_draw_int (tc, 100, 5000)
                                : (unsigned long) hegel_draw_int (tc, 1000000, 50000000);
  int n;
  struct pll_rate_tbl *t;
  setup (tc, osc, &n, &t);
  unsigned long drate = (unsigned long) hegel_draw_i64 (tc, 0, 4000000000LL);
  char note[96];
  snprintf (note, sizeof note, "osc=%lu n=%d drate=%lu", osc, n, drate);
  hegel_note (tc, note);

  unsigned long bp = osc;
  unsigned long want = fw_determine (vco_c, drate, &bp);
  vco_c->ops->set_rate (vco_c->hw, drate, osc);
  fw_warns = 0;
  unsigned long got = vco_c->ops->recalc_rate (vco_c->hw, osc);
  HEGEL_ASSERT (fw_warns == 0, "WARN in vco recalc_rate after set_rate");
  if (round_osc)
    HEGEL_ASSERT (got == want, "vco: determine %lu, runs at %lu (osc %lu)", want, got, osc);
  else
    HEGEL_ASSERT (got == want, "vco (osc not a multiple of 10 kHz): determine %lu, "
                  "runs at %lu (osc %lu)", want, got, osc);
}

static void test_pll_programs_chosen_p (hegel_testcase *tc)
{
  unsigned long osc = 10000UL * (unsigned long) hegel_draw_int (tc, 100, 5000);
  int n;
  struct pll_rate_tbl *t;
  setup (tc, osc, &n, &t);
  unsigned long drate = (unsigned long) hegel_draw_i64 (tc, 0, 4000000000LL);
  char note[96];
  snprintf (note, sizeof note, "osc=%lu n=%d drate=%lu", osc, n, drate);
  hegel_note (tc, note);

  unsigned long vco_rate = 0;
  int idx = -1;
  clk_pll_round_rate_index (pll_c->hw, drate, &vco_rate, &idx);
  if (idx >= n)
    idx = n - 1;   /* the loop ran off the end: the last entry was chosen */
  HEGEL_ASSERT (idx >= 0, "round_rate_index gave index %d", idx);
  pll_c->ops->set_rate (pll_c->hw, drate, vco_rate);
  u32 p = (cfg_reg >> 8) & 7;
  HEGEL_ASSERT (p == t[idx].p, "pll set_rate(%lu) programmed p=%u, the entry it rounds to "
                "(%d) has p=%u", drate, p, idx, t[idx].p);
}

static void test_pll_end_to_end (hegel_testcase *tc)
{
  unsigned long osc = 10000UL * (unsigned long) hegel_draw_int (tc, 100, 5000);
  int n;
  struct pll_rate_tbl *t;
  setup (tc, osc, &n, &t);
  /* a running state: the vco programmed to some entry first */
  int start = hegel_draw_int (tc, 0, n - 1);
  vco_c->ops->set_rate (vco_c->hw, vco_calc_rate (vco_c->hw, osc, start), osc);
  unsigned long drate = (unsigned long) hegel_draw_i64 (tc, 0, 4000000000LL);
  char note[96];
  snprintf (note, sizeof note, "osc=%lu n=%d start=%d drate=%lu", osc, n, start, drate);
  hegel_note (tc, note);

  unsigned long vco_cur = fw_rate (vco_c);
  unsigned long bp = vco_cur;
  unsigned long pll_cur = fw_rate (pll_c);
  unsigned long want = fw_determine (pll_c, drate, &bp);
  if (want == pll_cur)
    return;   /* clk_core_set_rate_nolock: already at the rate, nothing is set */
  unsigned long osc_bp = osc;
  unsigned long vco_target = fw_determine (vco_c, bp, &osc_bp);
  /* the framework re-rates the parent only when best_parent_rate differs */
  if (bp != vco_cur)
    vco_c->ops->set_rate (vco_c->hw, vco_target, osc);
  unsigned long vco_now = vco_c->ops->recalc_rate (vco_c->hw, osc);
  pll_c->ops->set_rate (pll_c->hw, want, vco_now);
  unsigned long got = pll_c->ops->recalc_rate (pll_c->hw, vco_now);
  HEGEL_ASSERT (got == want, "pll: determine_rate(%lu) = %lu (vco %lu), after set_rate the "
                "pll runs at %lu (vco %lu)", drate, want, bp, got, vco_now);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_vco_roundtrip, 1000);
  rc |= hegel_run_test_result_n (test_pll_programs_chosen_p, 1000);
  rc |= hegel_run_test_result_n (test_pll_end_to_end, 1000);
  return rc;
}
