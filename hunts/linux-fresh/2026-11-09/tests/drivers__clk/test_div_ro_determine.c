/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Read-only dividers (CLK_DIVIDER_READ_ONLY): .determine_rate goes through
** divider_ro_determine_rate with the value in the register.  Properties:
**   - without CLK_SET_RATE_PARENT the determined rate equals .recalc_rate
**     for the same register (the rate the clock actually runs at), including
**     the zero-divisor values recalc accepts under CLK_DIVIDER_ALLOW_ZERO
**     (recalc treats them as bypass: parent rate);
**   - with CLK_SET_RATE_PARENT the parent is asked for request * div,
**     saturated (not wrapped) on overflow, and the result is
**     ceil(new parent / div).
** Register values that would make recalc WARN (zero divisor without
** ALLOW_ZERO) are excluded: that is a broken register, not a request. */
#include "div_harness.h"

static u32 reg;

static void test_ro_determine (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_divider d;
  struct clk_hw parent = { 0 };
  char buf[256];

  div_reset (tc);
  div_gen_cfg (tc, &c, DM_ALL_BUT_EVEN, 16);
  c.flags |= CLK_DIVIDER_READ_ONLY;
  if (hegel_draw_bool (tc))
    c.flags |= CLK_DIVIDER_ALLOW_ZERO;
  unsigned int mask = div_fmask (c.width);
  unsigned int v = hegel_draw_bool (tc) ? div_draw_valid_val (tc, &c)
                                        : (unsigned int) hegel_draw_int (tc, 0, (int) mask);
  u64 model = div_model_div (&c, v);
  hegel_assume (tc, model != 0 || (c.flags & CLK_DIVIDER_ALLOW_ZERO));
  bool srp = hegel_draw_bool (tc);
  unsigned long p = div_draw_parent (tc);
  unsigned long rate = srp && hegel_draw_bool (tc)
                         ? (unsigned long) hegel_draw_u64 (tc, 0, ULONG_MAX)
                         : (unsigned long) hegel_draw_u64 (tc, 0, 1ull << 36);
  div_note_cfg (tc, &c);
  snprintf (buf, sizeof buf, "val=%u (div %llu) parent=%lu rate=%lu set_rate_parent=%d", v,
            (unsigned long long) model, p, rate, srp);
  hegel_note (tc, buf);

  memset (&d, 0, sizeof d);
  d.reg = &reg;
  d.width = c.width;
  d.flags = (u16) c.flags;
  d.table = c.table;
  reg = v;

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = p;
  if (srp) {
    d.hw.shim_flags = CLK_SET_RATE_PARENT;
    div_gen_parent_model (tc, 1ul << 36);
    parent.shim_round = div_pm_round_cb;
    req.best_parent_hw = &parent;
  }
  int ret = clk_divider_ro_ops.determine_rate (&d.hw, &req);
  HEGEL_ASSERT (ret == 0, "ro determine_rate returned %d", ret);

  if (!srp) {
    unsigned long cur = clk_divider_ro_ops.recalc_rate (&d.hw, p);
    HEGEL_ASSERT (req.rate == cur, "ro determine %lu != recalc %lu for the same register",
                  req.rate, cur);
  } else {
    u64 t;
    if (__builtin_mul_overflow ((u64) rate, model, &t))
      t = ULONG_MAX;
    unsigned long want_parent = div_pm_round ((unsigned long) t);
    HEGEL_ASSERT (req.best_parent_rate == want_parent,
                  "ro: parent asked for the wrong rate: got %lu, round(sat(%lu*%llu)) = %lu",
                  req.best_parent_rate, rate, (unsigned long long) model, want_parent);
    if (model) {
      HEGEL_ASSERT (req.rate == div_ceil (req.best_parent_rate, model),
                    "ro: rate %lu != ceil(%lu / %llu)", req.rate, req.best_parent_rate,
                    (unsigned long long) model);
    }
  }
}

int main (void)
{
  hegel_run_test_n (test_ro_determine, 2000);
  return 0;
}
