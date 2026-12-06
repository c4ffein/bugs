/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* CLK_DIVIDER_EVEN_INTEGERS: divisor = 2 * (val + 1), so only 2, 4, 6, ...
** are achievable.
**   1. divider_get_val(rate, parent) contract: either -EINVAL, or a value
**      whose divisor is exactly DIV_ROUND_UP(parent, rate) (or the field's
**      maximum when that divisor is beyond it: the min_t clamp).  Reading
**      the code: _is_valid_div accepts odd divisors, and _get_val computes
**      (div >> 1) - 1, so div 3 programs divisor 2 and div 1 underflows to
**      UINT_MAX, clamped to the mask = the LARGEST divisor.
**   2. determine_rate (no CLK_SET_RATE_PARENT) returns a rate an even
**      divisor produces, and set_rate of it programs that rate. */
#include "div_harness.h"

static void gen_even (hegel_testcase *tc, struct div_cfg *c, unsigned long *p)
{
  div_reset (tc);
  div_gen_cfg (tc, c, DM_BIT (DM_EVEN), 16);
  *p = div_draw_parent (tc);
  div_note_cfg (tc, c);
}

static void test_even_get_val (hegel_testcase *tc)
{
  struct div_cfg c;
  unsigned long p;
  char buf[256];

  gen_even (tc, &c, &p);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 1, p);
  snprintf (buf, sizeof buf, "parent=%lu rate=%lu", p, rate);
  hegel_note (tc, buf);

  u64 need = div_ceil (p, rate);
  u64 maxdiv = div_model_maxdiv (&c);
  int v = divider_get_val (rate, p, c.table, c.width, c.flags);
  if (v < 0)
    return;
  u64 got = div_model_div (&c, (unsigned int) v);
  HEGEL_ASSERT (got == need || (need > maxdiv && got == maxdiv),
                "get_val(%lu, %lu) = %d: divisor %llu, needed %llu (max %llu)", rate, p, v,
                (unsigned long long) got, (unsigned long long) need, (unsigned long long) maxdiv);
}

static void test_even_determine_set (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_hw hw = { 0 };
  unsigned long p;
  char buf[256];

  gen_even (tc, &c, &p);
  if (hegel_draw_bool (tc))
    c.flags |= CLK_DIVIDER_ROUND_CLOSEST;
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 1, p);
  snprintf (buf, sizeof buf, "parent=%lu rate=%lu flags=0x%lx", p, rate, c.flags);
  hegel_note (tc, buf);

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = p;
  divider_determine_rate (&hw, &req, c.table, c.width, c.flags);

  bool achievable = false;
  for (unsigned int i = 0; i < div_nvals (&c) && !achievable; i++)
    achievable = div_ceil (p, div_model_div (&c, i)) == req.rate;
  HEGEL_ASSERT (achievable, "determined %lu is produced by no even divisor", req.rate);

  int v = divider_get_val (req.rate, p, c.table, c.width, c.flags);
  HEGEL_ASSERT (v >= 0, "get_val rejects the determined rate %lu", req.rate);
  unsigned long r2 = divider_recalc_rate (&hw, p, (unsigned int) v, c.table, c.flags, c.width);
  HEGEL_ASSERT (r2 == req.rate, "determined %lu, set_rate programs val %d giving %lu", req.rate,
                v, r2);
}

int main (void)
{
  int fail = 0;
  fail |= hegel_run_test_result_n (test_even_get_val, 1000);
  fail |= hegel_run_test_result_n (test_even_determine_set, 1000);
  return fail;
}
