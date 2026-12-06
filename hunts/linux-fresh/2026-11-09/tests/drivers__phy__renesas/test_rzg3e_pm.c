/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rzg3e-usb3.c: system sleep cycles (noirq suspend / resume).
**
** The test plays the PM core around each cycle: device_prepare takes a
** runtime-PM reference (pm_runtime_get_noresume), then suspend_noirq,
** resume_noirq, and device_complete drops the reference (pm_runtime_put),
** whatever resume returned.  Between cycles the PHY consumer may call
** phy init.
**
** Run 1 (no faults), properties per cycle:
**   - the runtime-PM usage count is the same after the cycle as before;
**   - the shared reset is deasserted again after the cycle (level 1) and
**     never asserted more often than deasserted;
**   - after a resume the next phy init skips the re-init (skip_reinit),
**     after a suspend it does not.
** Run 2 (faults injected into resume: reset deassert fails, runtime resume
** fails, SRAM never ready), properties over any sequence of cycles:
**   - no runtime-PM usage underflow, no shared-reset assert without a
**     matching deassert (both are kernel WARNs).  suspend_noirq drops a
**     reference and asserts the reset unconditionally, so a cycle after a
**     failed resume does both once too often.
*/
#include "hegel_c.h"
#include "phy-rzg3e-usb3.c"

static struct platform_device pdev;
static struct reset_control rstc;

static struct rz_usb3 * setup (hegel_testcase * tc)
{
  static struct device_node np;
  sim_mmio_setup (0x1100, 0);
  memset (&np, 0, sizeof np);
  memset (&rstc, 0, sizeof rstc);
  sim_pdev_init (&pdev, &np);
  pdev.dev.rstc = &rstc;
  int ret = rzg3e_phy_usb3_probe (&pdev);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  return pdev.dev.drvdata;
}

static void run_cycles (hegel_testcase * tc, bool faults)
{
  struct rz_usb3 * r = setup (tc);
  struct device * dev = &pdev.dev;
  struct phy * p = sim_last_phy;
  const struct dev_pm_ops * pm = rzg3e_phy_usb3_driver.driver.pm;
  HEGEL_ASSERT (pm && pm->suspend_noirq && pm->resume_noirq, "no noirq PM ops");

  int n = hegel_draw_int (tc, 1, 6);
  for (int k = 0; k < n; k++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    bool init_first = HEGEL_DRAW_BOOL ();
    int fault = faults ? hegel_draw_int (tc, 0, 3) : 0;   /* 0 none, 1 reset, 2 rpm, 3 sram */
    hegel_stop_span (tc, 0);

    if (init_first) {
      bool skip = r->skip_reinit;
      int log0 = sim.nlog;
      sim_set32 (USB3_TEST_RAMCTRL, USB3_TEST_RAMCTRL_SRAM_INIT_DONE);
      int ret = p->ops->init (p);
      HEGEL_ASSERT (ret == 0, "phy init returned %d", ret);
      if (!faults)
        HEGEL_ASSERT ((sim.nlog == log0) == skip, "init wrote=%d with skip_reinit=%d",
                      sim.nlog != log0, skip);
    }

    int usage0 = dev->rpm_usage, level0 = rstc.deasserted;
    char note[96];
    snprintf (note, sizeof note, "cycle %d: fault=%d usage=%d reset_level=%d", k, fault,
              usage0, level0);
    hegel_note (tc, note);

    pm_runtime_get_noresume (dev);                 /* device_prepare */
    int s = pm->suspend_noirq (dev);
    HEGEL_ASSERT (s == 0, "suspend returned %d", s);
    if (!faults) HEGEL_ASSERT (!r->skip_reinit, "skip_reinit set after suspend");

    rstc.fail_deassert = fault == 1;
    dev->rpm_fail_resume = fault == 2;
    sim_set32 (USB3_TEST_RAMCTRL, fault == 3 ? 0 : USB3_TEST_RAMCTRL_SRAM_INIT_DONE);
    int rr = pm->resume_noirq (dev);
    rstc.fail_deassert = 0;
    dev->rpm_fail_resume = 0;
    HEGEL_ASSERT ((rr == 0) == (fault == 0), "resume returned %d with fault %d", rr, fault);
    pm_runtime_put (dev);                          /* device_complete */

    HEGEL_ASSERT (dev->rpm_usage_underflow == 0, "runtime PM usage count underflow");
    HEGEL_ASSERT (rstc.underflow == 0, "shared reset asserted without a matching deassert");
    if (!faults) {
      HEGEL_ASSERT (dev->rpm_usage == usage0, "usage %d -> %d over a cycle", usage0,
                    dev->rpm_usage);
      HEGEL_ASSERT (rstc.deasserted == level0 && level0 == 1, "reset level %d -> %d", level0,
                    rstc.deasserted);
      HEGEL_ASSERT (r->skip_reinit, "skip_reinit not set after a good resume");
    }
  }
}

static void test_clean (hegel_testcase * tc) { run_cycles (tc, false); }
static void test_faults (hegel_testcase * tc) { run_cycles (tc, true); }

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_clean, 300);
  rc |= hegel_run_test_result_n (test_faults, 600);
  return rc;
}
