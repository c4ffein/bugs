/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* PFD determine_rate with a 0 Hz request (drivers/clk/imx/clk-pfd.c and
** clk-pfdv2.c are in separate tests; this one is clk-pfd.c).
**
** A determine_rate request may carry rate 0 (clk_round_rate / clk_set_rate
** with 0 reach the op after clamping to min_rate, 0 by default).  Property:
** determine_rate(0) does not crash and returns an achievable rate (parent *
** 18 / f, f in 12..35); recalc_rate on a register whose frac field is 0
** (a value the hardware can hold) does not crash either.
** Suspected red: both divide by zero (do_div(tmp, req->rate) and
** do_div(tmp, frac)); clk-pfdv2.c guards recalc (frac 0 -> 0) and set_rate
** (rate 0 -> -EINVAL) but clk-pfd.c guards neither. */
#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/clk/imx/clk-pfd.c"
#include "tpfd_model.h"

static void test_pfd_zero_rate (hegel_testcase * tc)
{
  char buf[160];
  unsigned long parent = tpfd_draw_parent (tc);
  int idx = hegel_draw_int (tc, 0, 3);
  int which = hegel_draw_int (tc, 0, 1);
  snprintf (buf, sizeof buf, "parent %lu idx %d: %s", parent, idx,
            which ? "recalc_rate with frac 0" : "determine_rate(0)");
  hegel_note (tc, buf);
  tpfd_reset_model (0, -1, 0);
  shim_nclks = 0;
  shim_clk_register_ret = 0;
  struct clk_hw * hw = imx_clk_hw_pfd ("pfd", "pll2_bus", (void __iomem *) TPFD_BASE, (u8) idx);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = shim_clk_find (hw)->ops;
  if (which) {
    unsigned long r = ops->recalc_rate (hw, parent);
    (void) r;
  } else {
    struct clk_rate_request req;
    memset (&req, 0, sizeof req);
    req.rate = 0;
    req.best_parent_rate = parent;
    ops->determine_rate (hw, &req);
    int ok = 0;
    unsigned f;
    for (f = 12; f <= 35; f++)
      if (req.rate == tpfd_out (parent, f)) ok = 1;
    HEGEL_ASSERT (ok, "determine_rate(0) -> %lu, not an achievable rate", req.rate);
  }
  free (to_clk_pfd (hw));
}

int main (void)
{
  hegel_run_test_n (test_pfd_zero_rate, 200);
  return 0;
}
