/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Differential: divider_determine_rate without CLK_SET_RATE_PARENT against a
** brute force over every valid register value.
**   default:        the highest achievable rate <= request; if none, the
**                   lowest achievable rate (largest divisor);
**   ROUND_CLOSEST:  an achievable rate at minimal distance from the request.
** Request 0 is treated as 1 by the kernel (clk_round_rate(clk, 0) asks for
** the lowest rate).  Parent <= 2^32-1, request <= parent. */
#include "div_harness.h"

static void test_bestdiv_model (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_hw hw = { 0 };
  char buf[256];

  div_reset (tc);
  div_gen_cfg (tc, &c, DM_ALL_BUT_EVEN, 16);
  bool closest = hegel_draw_bool (tc);
  if (closest)
    c.flags |= CLK_DIVIDER_ROUND_CLOSEST;
  unsigned long p = div_draw_parent (tc);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 0, p);
  div_note_cfg (tc, &c);
  snprintf (buf, sizeof buf, "parent=%lu rate=%lu", p, rate);
  hegel_note (tc, buf);

  u64 want = rate ? rate : 1;
  u64 best_below = 0, lowest = UINT64_MAX, best_dist = UINT64_MAX;
  for (unsigned int i = 0; i < div_nvals (&c); i++) {
    u64 d = div_model_div (&c, div_val_at (&c, i));
    if (!d)
      continue;
    u64 r = div_ceil (p, d);
    if (r <= want && r > best_below)
      best_below = r;
    if (r < lowest)
      lowest = r;
    if (div_absdiff (r, want) < best_dist)
      best_dist = div_absdiff (r, want);
  }

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = p;
  divider_determine_rate (&hw, &req, c.table, c.width, c.flags);
  snprintf (buf, sizeof buf, "determined rate=%lu (model: below=%llu lowest=%llu dist=%llu)",
            req.rate, (unsigned long long) best_below, (unsigned long long) lowest,
            (unsigned long long) best_dist);
  hegel_note (tc, buf);

  if (closest) {
    HEGEL_ASSERT (div_absdiff (req.rate, want) == best_dist,
                  "ROUND_CLOSEST: |%lu - %llu| = %llu, best achievable distance %llu", req.rate,
                  (unsigned long long) want, (unsigned long long) div_absdiff (req.rate, want),
                  (unsigned long long) best_dist);
  } else {
    u64 expect = best_below ? best_below : lowest;
    HEGEL_ASSERT (req.rate == expect, "round-up: determined %lu, model %llu", req.rate,
                  (unsigned long long) expect);
  }
}

int main (void)
{
  hegel_run_test_n (test_bestdiv_model, 2000);
  return 0;
}
