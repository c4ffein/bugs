/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* i.MX6 PFD (drivers/clk/imx/clk-pfd.c) determine_rate / set_rate for low
** targets, 1 Hz .. parent * 18 / 36.
**
** The slowest output is parent * 18 / 35 (frac clamped to 35).  Property:
** for any target below it, determine_rate returns parent * 18 / 35 and
** set_rate programs frac 35 (the code clamps frac > 35 to 35).
** Suspected red: frac is computed in a u64 and stored in a u8 before the
** clamp, so for targets below parent * 18 / 255.5 the u8 keeps the low 8
** bits of the quotient (e.g. parent 480 MHz, target 30 MHz: 288 -> 32) and
** the PFD runs faster than its slowest setting, or anywhere in range. */
#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/clk/imx/clk-pfd.c"
#include "tpfd_model.h"

static void test_pfd_lowrate (hegel_testcase * tc)
{
  char buf[200];
  unsigned long parent = tpfd_draw_parent (tc);
  int idx = hegel_draw_int (tc, 0, 3);
  unsigned long target = (unsigned long) hegel_draw_u64 (tc, 1, (uint64_t) parent * 18 / 36);
  snprintf (buf, sizeof buf, "parent %lu idx %d target %lu", parent, idx, target);
  hegel_note (tc, buf);

  tpfd_reset_model (0x12121212u, -1, 0);
  shim_nclks = 0;
  shim_clk_register_ret = 0;
  struct clk_hw * hw = imx_clk_hw_pfd ("pfd", "pll2_bus", (void __iomem *) TPFD_BASE, (u8) idx);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = shim_clk_find (hw)->ops;

  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = target;
  req.best_parent_rate = parent;
  ops->determine_rate (hw, &req);
  uint64_t slowest = tpfd_out (parent, 35);
  HEGEL_ASSERT (req.rate == slowest, "determine_rate(%lu), parent %lu: %lu, the slowest "
                "setting is %llu", target, parent, req.rate, (unsigned long long) slowest);
  ops->set_rate (hw, target, parent);
  unsigned f = (FM.v >> (8 * idx)) & 0x3f;
  HEGEL_ASSERT (f == 35, "set_rate(%lu), parent %lu: frac %u, expected 35", target, parent, f);
  free (to_clk_pfd (hw));
}

int main (void)
{
  hegel_run_test_n (test_pfd_lowrate, 500);
  return 0;
}
