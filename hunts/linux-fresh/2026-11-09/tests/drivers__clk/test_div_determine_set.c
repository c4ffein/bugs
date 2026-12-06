/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* divider_determine_rate (no CLK_SET_RATE_PARENT) then divider_get_val, the
** sequence clk_set_rate runs (determine_rate, then .set_rate with the rate it
** returned).  Properties:
**   - the parent rate is left alone;
**   - the determined rate is one some valid register value produces;
**   - divider_get_val accepts it, and the value it returns produces it;
**   - without ROUND_CLOSEST the rate does not exceed the request when some
**     divisor allows it. */
#include "div_harness.h"

static void test_determine_set (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_hw hw = { 0 };
  char buf[256];

  div_reset (tc);
  div_gen_cfg (tc, &c, DM_ALL_BUT_EVEN, 16);
  if (hegel_draw_bool (tc))
    c.flags |= CLK_DIVIDER_ROUND_CLOSEST;
  unsigned long p = div_draw_parent (tc);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 1, p);
  div_note_cfg (tc, &c);
  snprintf (buf, sizeof buf, "parent=%lu rate=%lu", p, rate);
  hegel_note (tc, buf);

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = p;
  int ret = divider_determine_rate (&hw, &req, c.table, c.width, c.flags);
  snprintf (buf, sizeof buf, "determined rate=%lu", req.rate);
  hegel_note (tc, buf);
  HEGEL_ASSERT (ret == 0, "determine_rate returned %d", ret);
  HEGEL_ASSERT (req.best_parent_rate == p, "parent rate changed %lu -> %lu", p,
                req.best_parent_rate);

  bool achievable = false, some_below = false;
  for (unsigned int i = 0; i < div_nvals (&c); i++) {
    u64 d = div_model_div (&c, div_val_at (&c, i));
    if (!d)
      continue;
    u64 r = div_ceil (p, d);
    if (r == req.rate)
      achievable = true;
    if (r <= rate)
      some_below = true;
  }
  HEGEL_ASSERT (achievable, "determined rate %lu is produced by no valid divisor", req.rate);
  if (!(c.flags & CLK_DIVIDER_ROUND_CLOSEST) && some_below)
    HEGEL_ASSERT (req.rate <= rate, "determined %lu > requested %lu though a divisor allows it",
                  req.rate, rate);

  int v = divider_get_val (req.rate, p, c.table, c.width, c.flags);
  HEGEL_ASSERT (v >= 0, "divider_get_val rejects the determined rate %lu (ret %d)", req.rate, v);
  unsigned long r2 = divider_recalc_rate (&hw, p, (unsigned int) v, c.table, c.flags, c.width);
  HEGEL_ASSERT (r2 == req.rate, "set_rate(%lu) would program val %d giving %lu", req.rate, v, r2);
}

int main (void)
{
  hegel_run_test_n (test_determine_set, 2000);
  return 0;
}
