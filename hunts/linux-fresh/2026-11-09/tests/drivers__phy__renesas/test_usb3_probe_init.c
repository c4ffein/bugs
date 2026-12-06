/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen3-usb3.c: probe and init.
**
** Drawn: each of the two reference clocks absent / present, its rate 0 or
** not, its prepare failing; the "renesas,ssc-range" property (absent, a
** supported value, any value); PHY creation / provider failures.
**
** Properties:
**   - probe succeeds iff some clock reported a non-zero rate (and the
**     framework calls succeeded); clocks are left disabled (balanced);
**   - runtime PM: after probe, the enable/disable depth is 0 on success and
**     back to its initial 1 on failure; probe never runs an unbalanced
**     pm_runtime_disable (an error path taken before pm_runtime_enable()
**     still jumps to the label that disables);
**   - init (after a successful probe): VBUS_EN written; when only USB_EXTAL
**     clocks the PHY, CLKSET0/CLKSET1/PHY_ENABLE get the documented values,
**     CLKSET1 ends with PHYRESET released, and SSC_SET is written iff the
**     range is one of 4980/4492/4003, with the matching range field.
*/
#include "hegel_c.h"
#include "phy-rcar-gen3-usb3.c"

static void test_probe_init (hegel_testcase * tc)
{
  sim_mmio_setup (0x100, 0);
  static struct platform_device pdev;
  static struct device_node np;
  static struct clk c3s, cext;
  memset (&np, 0, sizeof np);
  memset (&c3s, 0, sizeof c3s);
  memset (&cext, 0, sizeof cext);
  sim_pdev_init (&pdev, &np);

  bool has3s = HEGEL_DRAW_BOOL (), hasext = HEGEL_DRAW_BOOL ();
  if (has3s) {
    c3s.rate = HEGEL_DRAW_BOOL () ? 100000000UL : 0;
    c3s.fail_prepare = hegel_draw_int (tc, 0, 4) == 0;
    pdev.dev.clks[pdev.dev.nclks].name = "usb3s_clk";
    pdev.dev.clks[pdev.dev.nclks++].clk = &c3s;
  }
  if (hasext) {
    cext.rate = HEGEL_DRAW_BOOL () ? 50000000UL : 0;
    cext.fail_prepare = hegel_draw_int (tc, 0, 4) == 0;
    pdev.dev.clks[pdev.dev.nclks].name = "usb_extal";
    pdev.dev.clks[pdev.dev.nclks++].clk = &cext;
  }
  int sscsel = hegel_draw_int (tc, 0, 5);
  u32 ssc = 0;
  if (sscsel >= 1 && sscsel <= 3) ssc = sscsel == 1 ? 4980 : sscsel == 2 ? 4492 : 4003;
  if (sscsel == 4) ssc = (u32) hegel_draw_u64 (tc, 1, UINT32_MAX);
  if (sscsel != 0) sim_of_add_prop (&np, "renesas,ssc-range", true, ssc);
  pdev.dev.phy_create_fail_at = hegel_draw_int (tc, 0, 9) == 0 ? 0 : -1;
  pdev.dev.provider_fail = hegel_draw_int (tc, 0, 9) == 0;

  bool r3s = has3s && !c3s.fail_prepare && c3s.rate;
  bool rext = hasext && !cext.fail_prepare && cext.rate;
  char note[160];
  snprintf (note, sizeof note,
            "usb3s: has=%d rate=%lu fail=%d; extal: has=%d rate=%lu fail=%d; ssc=%u; "
            "phy_fail=%d prov_fail=%d", has3s, c3s.rate, c3s.fail_prepare, hasext, cext.rate,
            cext.fail_prepare, ssc, pdev.dev.phy_create_fail_at, pdev.dev.provider_fail);
  hegel_note (tc, note);

  int ret = rcar_gen3_phy_usb3_probe (&pdev);
  snprintf (note, sizeof note, "probe=%d rpm_disable_depth=%d unbalanced_enable=%d", ret,
            pdev.dev.rpm_disable_depth, pdev.dev.rpm_unbalanced_enable);
  hegel_note (tc, note);

  HEGEL_ASSERT (c3s.enabled == 0 && cext.enabled == 0, "probe left a clock enabled");
  bool want_ok = (r3s || rext) && pdev.dev.phy_create_fail_at < 0 && !pdev.dev.provider_fail;
  HEGEL_ASSERT ((ret == 0) == want_ok, "probe returned %d, expected success=%d", ret, want_ok);
  if (ret == 0)
    HEGEL_ASSERT (pdev.dev.rpm_disable_depth == 0, "runtime PM not enabled after probe");
  else
    HEGEL_ASSERT (pdev.dev.rpm_disable_depth == 1,
                  "failed probe left runtime PM disable depth %d (initial 1)",
                  pdev.dev.rpm_disable_depth);
  if (ret != 0) return;

  struct rcar_gen3_usb3 * r = pdev.dev.drvdata;
  HEGEL_ASSERT (r->ssc_range == ssc, "ssc_range %u, want %u", r->ssc_range, ssc);
  sim_set16 (USB30_SSC_SET, 0xdead);
  ret = r->phy->ops->init (r->phy);
  HEGEL_ASSERT (ret == 0, "init returned %d", ret);
  HEGEL_ASSERT (sim_reg16 (USB30_VBUS_EN) == VBUS_EN_VBUS_EN, "VBUS_EN not written");
  if (!r3s && rext) {
    u16 want1 = CLKSET1_USB30_PLL_MULTI_USB_EXTAL | CLKSET1_REF_CLKDIV | CLKSET1_PRIVATE_2_1;
    HEGEL_ASSERT (sim_reg16 (USB30_CLKSET1) == want1, "CLKSET1 %#x, want %#x",
                  sim_reg16 (USB30_CLKSET1), want1);
    HEGEL_ASSERT (sim_reg16 (USB30_CLKSET0) == (CLKSET0_PRIVATE | CLKSET0_USB30_FSEL_USB_EXTAL),
                  "CLKSET0 %#x", sim_reg16 (USB30_CLKSET0));
    HEGEL_ASSERT (sim_reg16 (USB30_PHY_ENABLE) == PHY_ENABLE_RESET_EN, "PHY_ENABLE %#x",
                  sim_reg16 (USB30_PHY_ENABLE));
    u16 s = sim_reg16 (USB30_SSC_SET);
    if (ssc == 4980 || ssc == 4492 || ssc == 4003) {
      u16 range = ssc == 4980 ? SSC_SET_RANGE_4980 : ssc == 4492 ? SSC_SET_RANGE_4492
                                                                 : SSC_SET_RANGE_4003;
      HEGEL_ASSERT (s == (SSC_SET_SSC_EN | range), "SSC_SET %#x for range %u", s, ssc);
    } else {
      HEGEL_ASSERT (s == 0xdead, "SSC_SET written (%#x) for unsupported range %u", s, ssc);
    }
  } else {
    HEGEL_ASSERT (sim_reg16 (USB30_SSC_SET) == 0xdead && sim_reg16 (USB30_CLKSET1) == 0,
                  "USB_EXTAL setup ran although usb3s_clk is in use");
  }
}

int main (void)
{
  hegel_run_test_n (test_probe_init, 1000);
  return 0;
}
