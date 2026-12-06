/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* divider_determine_rate WITH CLK_SET_RATE_PARENT: clk_divider_bestdiv walks
** every valid divisor i, asks the parent for rate * i (clk_hw_round_rate,
** here a PLL model: [min, max] on a step grid, rounding down), and keeps the
** best ceil(parent_i / i).  Model: the same candidate set computed in u64
** with saturation, over every valid divisor (from the register-value model).
** Properties:
**   - default: the rate is the best candidate <= request (or, if no
**     candidate is <= request, the fallback: largest divisor, parent
**     round_rate(1));  ROUND_CLOSEST: the distance is the minimal one;
**   - best_parent_rate is a rate the parent can produce;
**   - rate == ceil(best_parent_rate / d) for some valid divisor d. */
#include "div_harness.h"

static int cmp_u64 (const void *a, const void *b)
{
  u64 x = *(const u64 *) a, y = *(const u64 *) b;
  return x < y ? -1 : x > y;
}

static void test_set_rate_parent (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_hw hw = { 0 }, parent = { 0 };
  char buf[256];
  const unsigned long top = 1ul << 36;

  div_reset (tc);
  div_gen_cfg (tc, &c, DM_ALL_BUT_EVEN, 16);
  bool closest = hegel_draw_bool (tc);
  if (closest)
    c.flags |= CLK_DIVIDER_ROUND_CLOSEST;
  div_gen_parent_model (tc, top);
  unsigned long saved = div_pm_round ((unsigned long) hegel_draw_u64 (tc, div_pm.min, div_pm.max));
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 0, top);
  div_note_cfg (tc, &c);
  snprintf (buf, sizeof buf, "parent model min=%lu max=%lu step=%lu current=%lu rate=%lu",
            div_pm.min, div_pm.max, div_pm.step, saved, rate);
  hegel_note (tc, buf);

  hw.shim_flags = CLK_SET_RATE_PARENT;
  parent.shim_round = div_pm_round_cb;

  /* valid divisors, ascending */
  unsigned int nv = div_nvals (&c), nd = 0;
  u64 *divs = hegel_alloc (tc, (size_t) nv * sizeof *divs);
  for (unsigned int i = 0; i < nv; i++) {
    u64 d = div_model_div (&c, div_val_at (&c, i));
    if (d)
      divs[nd++] = d;
  }
  qsort (divs, nd, sizeof *divs, cmp_u64);

  u64 want = rate ? rate : 1;
  u64 best_below = 0, best_dist = UINT64_MAX;
  bool any_below = false;
  for (unsigned int k = 0; k < nd; k++) {
    u64 d = divs[k], t;
    bool ovf = __builtin_mul_overflow (want, d, &t);
    if (ovf)
      t = ULONG_MAX;
    u64 now = div_ceil (div_pm_round ((unsigned long) t), d);
    if (now <= want) {
      any_below = true;
      if (now > best_below)
        best_below = now;
    }
    if (div_absdiff (now, want) < best_dist)
      best_dist = div_absdiff (now, want);
    if (ovf)
      break;
  }
  u64 fallback = div_ceil (div_pm_round (1), divs[nd - 1]);

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = saved;
  req.best_parent_hw = &parent;
  divider_determine_rate (&hw, &req, c.table, c.width, c.flags);
  snprintf (buf, sizeof buf, "determined rate=%lu parent=%lu (model below=%llu dist=%llu fb=%llu)",
            req.rate, req.best_parent_rate, (unsigned long long) best_below,
            (unsigned long long) best_dist, (unsigned long long) fallback);
  hegel_note (tc, buf);

  HEGEL_ASSERT (div_pm_round (req.best_parent_rate) == req.best_parent_rate,
                "best_parent_rate %lu is not a rate the parent produces", req.best_parent_rate);
  bool consistent = false;
  for (unsigned int k = 0; k < nd && !consistent; k++)
    consistent = div_ceil (req.best_parent_rate, divs[k]) == req.rate;
  HEGEL_ASSERT (consistent, "rate %lu is ceil(%lu / d) for no valid divisor d", req.rate,
                req.best_parent_rate);
  if (closest && best_dist >= want) {
    /* _is_best_div starts from best = 0 (distance = want): no candidate
    ** strictly closer than that means the fallback. */
    HEGEL_ASSERT (req.rate == fallback, "ROUND_CLOSEST, no candidate: determined %lu, fallback "
                  "%llu", req.rate, (unsigned long long) fallback);
  } else if (closest) {
    u64 dist = div_absdiff (req.rate, want);
    HEGEL_ASSERT (dist == best_dist, "ROUND_CLOSEST: distance %llu, best candidate %llu",
                  (unsigned long long) dist, (unsigned long long) best_dist);
  } else if (any_below) {
    HEGEL_ASSERT (req.rate == best_below, "determined %lu, best candidate <= %llu is %llu",
                  req.rate, (unsigned long long) want, (unsigned long long) best_below);
  } else {
    HEGEL_ASSERT (req.rate == fallback, "no candidate <= request: determined %lu, fallback %llu",
                  req.rate, (unsigned long long) fallback);
  }
}

int main (void)
{
  hegel_run_test_n (test_set_rate_parent, 1000);
  return 0;
}
