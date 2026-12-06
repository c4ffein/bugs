/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen3-pcie.c: probe and power sequences.
**
** Properties:
**   - probe: success iff PHY creation and provider registration succeed;
**     runtime PM depth 0 after success, back to 1 after failure;
**   - power_on clears PHY_CTRL.PHY_PWDN and power_off sets it, every other
**     bit of PHY_CTRL preserved, over a drawn op sequence from a drawn
**     initial register value; the lock is released after each op.
*/
#include "hegel_c.h"
#include "phy-rcar-gen3-pcie.c"

static void test_pcie (hegel_testcase * tc)
{
  sim_mmio_setup (0x5000, 0);
  static struct platform_device pdev;
  static struct device_node np;
  memset (&np, 0, sizeof np);
  sim_pdev_init (&pdev, &np);
  pdev.dev.phy_create_fail_at = hegel_draw_int (tc, 0, 9) == 0 ? 0 : -1;
  pdev.dev.provider_fail = hegel_draw_int (tc, 0, 9) == 0;
  bool want_ok = pdev.dev.phy_create_fail_at < 0 && !pdev.dev.provider_fail;

  int ret = rcar_gen3_phy_pcie_probe (&pdev);
  HEGEL_ASSERT ((ret == 0) == want_ok, "probe returned %d, expected success=%d", ret, want_ok);
  HEGEL_ASSERT (pdev.dev.rpm_disable_depth == (ret == 0 ? 0 : 1),
                "runtime PM disable depth %d after probe=%d", pdev.dev.rpm_disable_depth, ret);
  if (ret) return;
  HEGEL_ASSERT (pdev.dev.xlate == of_phy_simple_xlate, "provider xlate not the simple one");

  /* probe keeps its PHY only in its private struct, linked as the PHY's
  ** drvdata: recover it from the last PHY the shim created */
  struct phy * p = sim_last_phy;
  HEGEL_ASSERT (p != NULL, "no PHY recorded");
  struct rcar_gen3_phy * rp = phy_get_drvdata (p);
  HEGEL_ASSERT (rp && rp->phy == p, "PHY drvdata not linked");

  u32 v0 = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  sim_set32 (PHY_CTRL, v0);
  int n = hegel_draw_int (tc, 1, 10);
  for (int k = 0; k < n; k++) {
    bool on = HEGEL_DRAW_BOOL ();
    u32 before = sim_reg32 (PHY_CTRL);
    int r = on ? p->ops->power_on (p) : p->ops->power_off (p);
    u32 after = sim_reg32 (PHY_CTRL);
    HEGEL_ASSERT (r == 0, "power_%s returned %d", on ? "on" : "off", r);
    HEGEL_ASSERT ((after & ~PHY_CTRL_PHY_PWDN) == (before & ~PHY_CTRL_PHY_PWDN),
                  "power_%s changed other PHY_CTRL bits: %#x -> %#x", on ? "on" : "off",
                  before, after);
    HEGEL_ASSERT (!!(after & PHY_CTRL_PHY_PWDN) == !on, "PHY_PWDN=%d after power_%s",
                  !!(after & PHY_CTRL_PHY_PWDN), on ? "on" : "off");
    HEGEL_ASSERT (rp->lock.held == 0, "lock held after power op");
  }
}

int main (void)
{
  hegel_run_test_n (test_pcie, 500);
  return 0;
}
