/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* CLK_DIVIDER_ROUND_CLOSEST, no CLK_SET_RATE_PARENT, request ABOVE the
** parent rate.  The closest a divider can get is the smallest divisor, so
** determine_rate must return the highest achievable rate, and must not crash.
** Reading clk-divider.c: _div_round_closest computes down = parent / rate,
** which is 0 here, then DIV_ROUND_UP_ULL(parent, down) divides by zero (plain,
** ONE_BASED, MAX_AT_ZERO), or __rounddown_pow_of_two(0) shifts by -1
** (POWER_OF_TWO).  Fork mode turns a SIGFPE into a shrinkable failure. */
#include "div_harness.h"

static void test_closest_above_parent (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_hw hw = { 0 };
  char buf[256];

  div_reset (tc);
  div_gen_cfg (tc, &c, DM_ALL_BUT_EVEN, 16);
  c.flags |= CLK_DIVIDER_ROUND_CLOSEST;
  unsigned long p = div_draw_parent (tc);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, (u64) p + 1, 2 * (u64) p + 1);
  div_note_cfg (tc, &c);
  snprintf (buf, sizeof buf, "parent=%lu rate=%lu (> parent)", p, rate);
  hegel_note (tc, buf);

  u64 highest = 0;
  for (unsigned int i = 0; i < div_nvals (&c); i++) {
    u64 d = div_model_div (&c, div_val_at (&c, i));
    if (d && div_ceil (p, d) > highest)
      highest = div_ceil (p, d);
  }

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = p;
  divider_determine_rate (&hw, &req, c.table, c.width, c.flags);
  HEGEL_ASSERT (req.rate == highest, "ROUND_CLOSEST above parent: determined %lu, highest %llu",
                req.rate, (unsigned long long) highest);
}

int main (void)
{
  hegel_run_test_n (test_closest_above_parent, 1000);
  return 0;
}
