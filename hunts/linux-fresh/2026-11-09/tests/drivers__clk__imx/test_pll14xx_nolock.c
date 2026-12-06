/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* PLL14xx when the PLL never locks (drivers/clk/imx/clk-pll14xx.c):
** prepare and a divider-changing set_rate wait for LOCK with
** readl_poll_timeout and return its error.
**
** Properties, for a PLL whose LOCK bit never rises:
**  - prepare from reset returns -ETIMEDOUT;
**  - (contract with the clk core) after a failed prepare, is_prepared does
**    not report the PLL prepared: the core treats is_prepared as the
**    hardware truth (clk_disable_unused, clk_core_is_prepared);
**  - set_rate to a 1416x table rate whose m/p differ from the current ones
**    returns -ETIMEDOUT.
** Suspected red (second property): the failed prepare leaves RST set (and
** BYPASS set), so is_prepared answers 1 for a PLL that is not running. */
#include "tpll_common.h"

static void test_pll14xx_nolock (hegel_testcase * tc)
{
  char buf[160];
  int m, p, s, k;
  tpll_reset_model ();
  tpll_draw_dividers (tc, &m, &p, &s, &k);
  PM.reg[R_GNRL] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffULL) & ~(LOCK_STATUS | RST_MASK);
  PM.can_lock = 0;
  int op = hegel_draw_int (tc, 0, 1);
  snprintf (buf, sizeof buf, "GNRL_CTL 0x%08x m %d p %d s %d, %s", PM.reg[R_GNRL], m, p, s,
            op ? "set_rate" : "prepare");
  hegel_note (tc, buf);

  struct clk_hw * hw = tpll_register (&imx_1416x_pll);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = tpll_ops (hw);
  if (op == 0) {
    int r = ops->prepare (hw);
    HEGEL_ASSERT (r == -ETIMEDOUT, "prepare of a PLL that never locks returned %d", r);
    int ip = ops->is_prepared (hw);
    HEGEL_ASSERT (ip == 0, "prepare failed (%d) but is_prepared says %d (GNRL_CTL 0x%08x)", r,
                  ip, PM.reg[R_GNRL]);
  } else {
    const struct imx_pll14xx_rate_table * t = imx_pll1416x_tbl;
    int i = hegel_draw_int (tc, 0, (int) ARRAY_SIZE (imx_pll1416x_tbl) - 1);
    hegel_assume (tc, (int) t[i].mdiv != m || (int) t[i].pdiv != p);
    int r = ops->set_rate (hw, t[i].rate, 24000000);
    HEGEL_ASSERT (r == -ETIMEDOUT, "set_rate(%u) without lock returned %d", t[i].rate, r);
  }
  tpll_free (hw);
}

int main (void)
{
  hegel_run_test_n (test_pll14xx_nolock, 300);
  return 0;
}
