/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* i.MX7ULP / 8ULP PFD (drivers/clk/imx/clk-pfdv2.c) for low targets and 0.
**
** Properties:
**  - for a target below every candidate's slowest output (parent * 18 / 35
**    for 480 MHz, 528 MHz and the current parent), determine_rate returns
**    the slowest of those, and set_rate(target) programs frac 35;
**  - determine_rate(0) does not crash (set_rate rejects 0 with -EINVAL, so
**    the driver means 0 to be handled).
** Suspected red: as in clk-pfd.c, frac is stored in a u8 before the clamp
** (low targets give a wrapped frac), and determine_rate divides by the
** requested rate. */
#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/clk/imx/clk-pfdv2.c"
#include "tpfd_model.h"

static void test_pfdv2_lowrate (hegel_testcase * tc)
{
  char buf[200];
  unsigned long cur = tpfd_draw_parent (tc);
  int idx = hegel_draw_int (tc, 0, 3);
  uint64_t pmin = cur < 480000000UL ? cur : 480000000UL;
  unsigned long target = hegel_draw_int (tc, 0, 9) == 0
                         ? 0 : (unsigned long) hegel_draw_u64 (tc, 1, pmin * 18 / 36);
  snprintf (buf, sizeof buf, "parent %lu idx %d target %lu", cur, idx, target);
  hegel_note (tc, buf);
  int gate_bit = (idx + 1) * 8 - 1;
  tpfd_reset_model (0, gate_bit - 1, 1);
  shim_nclks = 0;
  shim_clk_register_ret = 0;
  struct clk_hw * hw = imx_clk_hw_pfdv2 (IMX_PFDV2_IMX7ULP, "pfd", "pll",
                                         (void __iomem *) TPFD_BASE, (u8) idx);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = shim_clk_find (hw)->ops;

  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = target;
  req.best_parent_rate = cur;
  ops->determine_rate (hw, &req);
  if (target == 0) {
    free (to_clk_pfdv2 (hw));
    return;                          /* not crashing is the property */
  }
  uint64_t slowest = tpfd_out (pmin, 35);
  HEGEL_ASSERT (req.rate == slowest, "determine_rate(%lu): %lu from parent %lu, the slowest "
                "candidate is %llu", target, req.rate, req.best_parent_rate,
                (unsigned long long) slowest);
  int r = ops->set_rate (hw, target, cur);
  unsigned f = (FM.v >> (8 * idx)) & 0x3f;
  HEGEL_ASSERT (r == 0 && f == 35, "set_rate(%lu), parent %lu: frac %u (ret %d), expected 35",
                target, cur, f, r);
  free (to_clk_pfdv2 (hw));
}

int main (void)
{
  hegel_run_test_n (test_pfdv2_lowrate, 500);
  return 0;
}
