/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* drivers/clk/clk-fixed-factor.c: rate = parent * mult / div (the DOC
** comment), recalc_rate computes it in 64 bits.  Registered through
** clk_hw_register_fixed_factor with drawn mult, div >= 1.  Properties:
**  - recalc_rate(p) == floor(p * mult / div) (u64 arithmetic, the result
**    fits an unsigned long here);
**  - determine_rate predicts the rate the clock will run at:
**    req.rate == recalc_rate(req.best_parent_rate), with and without
**    CLK_SET_RATE_PARENT (parent model: rounds down to a multiple of a
**    drawn step); set_rate is a no-op returning 0, which its comment
**    justifies by determine_rate returning exactly such values;
**  - recalc_accuracy passes the parent's through (no FIXED_ACCURACY flag).
** Suspect (from reading): determine_rate computes (parent / div) * mult,
** dividing first, while recalc_rate computes parent * mult / div; they
** differ whenever parent % div != 0 and mult > 1 (e.g. parent 11, div 3,
** mult 2: 6 predicted, 7 actual).  Expected red. */
#include "clk-fixed-factor.c"

struct parent_model { struct clk_hw hw; unsigned long step; };

static unsigned long parent_round (struct clk_hw * self, unsigned long rate)
{
  struct parent_model * p = (struct parent_model *) self;
  unsigned long r = rate - rate % p->step;
  return r ? r : p->step;
}

static void test_fixed_factor (hegel_testcase * tc)
{
  struct parent_model parent;
  unsigned mult = hegel_draw_int (tc, 1, HEGEL_DRAW_BOOL () ? 16 : 1000000);
  unsigned div = hegel_draw_int (tc, 1, HEGEL_DRAW_BOOL () ? 16 : 1000000);
  bool srp = HEGEL_DRAW_BOOL ();
  unsigned long p = hegel_draw_u64 (tc, 0, 10000000000UL), want, got, acc;
  struct clk_rate_request req;
  struct clk_hw * hw;
  char note[160];

  memset (&parent, 0, sizeof parent);
  parent.step = hegel_draw_u64 (tc, 1, 1000000);
  parent.hw.kc_round = parent_round;
  hw = clk_hw_register_fixed_factor (NULL, "ff", "parent", srp ? CLK_SET_RATE_PARENT : 0,
                                     mult, div);
  HEGEL_ASSERT (!IS_ERR (hw) && hw, "registration failed");
  hw->kc_parent = &parent.hw;
  snprintf (note, sizeof note, "mult %u div %u parent %lu set_rate_parent %d step %lu", mult, div,
            p, srp, parent.step);
  hegel_note (tc, note);

  want = (unsigned long) ((unsigned __int128) p * mult / div);
  got = clk_fixed_factor_ops.recalc_rate (hw, p);
  HEGEL_ASSERT (got == want, "recalc_rate(%lu) = %lu, want %lu", p, got, want);

  acc = hegel_draw_u64 (tc, 0, 1000000000);
  HEGEL_ASSERT (clk_fixed_factor_ops.recalc_accuracy (hw, acc) == acc, "accuracy changed");

  memset (&req, 0, sizeof req);
  req.rate = hegel_draw_u64 (tc, 0, 10000000000UL);
  req.best_parent_rate = p;
  HEGEL_ASSERT (clk_fixed_factor_ops.determine_rate (hw, &req) == 0, "determine_rate failed");
  if (!srp)
    HEGEL_ASSERT (req.best_parent_rate == p, "best_parent_rate changed without SET_RATE_PARENT");
  HEGEL_ASSERT (req.rate == clk_fixed_factor_ops.recalc_rate (hw, req.best_parent_rate),
                "determine_rate predicts %lu at parent %lu, the clock runs at %lu", req.rate,
                req.best_parent_rate, clk_fixed_factor_ops.recalc_rate (hw, req.best_parent_rate));
  HEGEL_ASSERT (clk_fixed_factor_ops.set_rate (hw, req.rate, req.best_parent_rate) == 0,
                "set_rate failed");
  clk_hw_unregister_fixed_factor (hw);
}

int main (void)
{
  hegel_run_test_n (test_fixed_factor, 1000);
  return 0;
}
