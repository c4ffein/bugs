/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk_fractional_divider_ops: .determine_rate (no CLK_SET_RATE_PARENT, no
** POWER_OF_TWO_PS, general approximation), then .set_rate with the rate it
** returned, then .recalc_rate — what clk_set_rate does.  Properties:
**   - the determined rate is nonzero (the hardware cannot run at 0 Hz:
**     m == 0 is read back by recalc as bypass, i.e. the parent rate) and
**     does not exceed the parent;
**   - recalc after set_rate equals the determined rate. */
#include "div_harness.h"

static u32 reg;

static void test_frac_determine_set (hegel_testcase *tc)
{
  struct clk_fractional_divider fd;
  char buf[256];

  div_reset (tc);
  int mw = hegel_draw_int (tc, 1, 16), nw = hegel_draw_int (tc, 1, 16);
  bool zb = hegel_draw_bool (tc);
  unsigned long p = (unsigned long) hegel_draw_u64 (tc, 2, 0xFFFFFFFFull);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 1, p - 1);
  snprintf (buf, sizeof buf, "mwidth=%d nwidth=%d zero_based=%d parent=%lu rate=%lu", mw, nw, zb,
            p, rate);
  hegel_note (tc, buf);

  memset (&fd, 0, sizeof fd);
  fd.reg = &reg;
  fd.mshift = 0;
  fd.mwidth = (u8) mw;
  fd.nshift = (u8) mw;
  fd.nwidth = (u8) nw;
  fd.flags = (u8) (zb ? CLK_FRAC_DIVIDER_ZERO_BASED : 0);
  reg = 0;

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = p;
  int ret = clk_fractional_divider_ops.determine_rate (&fd.hw, &req);
  HEGEL_ASSERT (ret == 0, "determine_rate returned %d", ret);
  HEGEL_ASSERT (req.best_parent_rate == p, "parent changed %lu -> %lu", p, req.best_parent_rate);
  snprintf (buf, sizeof buf, "determined rate=%lu", req.rate);
  hegel_note (tc, buf);
  HEGEL_ASSERT (req.rate <= p, "determined %lu above parent %lu", req.rate, p);
  HEGEL_ASSERT (req.rate != 0, "determined 0 Hz for request %lu", rate);

  ret = clk_fractional_divider_ops.set_rate (&fd.hw, req.rate, p);
  HEGEL_ASSERT (ret == 0, "set_rate returned %d", ret);
  unsigned long r = clk_fractional_divider_ops.recalc_rate (&fd.hw, p);
  HEGEL_ASSERT (r == req.rate, "determined %lu, after set_rate recalc gives %lu (reg 0x%08x)",
                req.rate, r, reg);
}

int main (void)
{
  hegel_run_test_n (test_frac_determine_set, 2000);
  return 0;
}
