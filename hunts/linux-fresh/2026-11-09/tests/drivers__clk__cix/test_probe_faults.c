/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* sky1_audss_clk_probe under fault injection: the N-th fallible call
** (devm allocation, ioremap, regmap init, reset/clk lookup, clk enable,
** reset deassert, devm action, clk_set_rate, clock registration, provider
** registration) fails, N drawn.  Properties:
**   - probe fails iff a fault was injected (a swallowed failure is a bug,
**     and so is a failure nobody injected);
**   - after the failed probe's devres is released (LIFO, as the driver
**     core does), every input clock is back to enable/prepare count 0,
**     and no disable ran on an already-disabled clock (the shim fails on
**     that, as the clk core WARNs);
**   - with no fault, probe leaves the device runtime-suspended with the
**     inputs off, and releasing devres keeps them off. */
#include "sky1_harness.h"

static void test_probe_fault (hegel_testcase *tc)
{
  sky1_world_reset ();
  sky1_draw_regs (tc);
  int at = hegel_draw_int (tc, 0, 240);  /* ~218 fallible calls in a full probe */
  g_fault_at = at;
  g_fault_count = 0;
  g_fault_armed = true;
  int ret = sky1_probe ();
  g_fault_armed = false;

  char note[128];
  snprintf (note, sizeof note, "fault at call %d of %d: %s -> probe %d", at, g_fault_count,
            g_fault_hit ? g_fault_hit : "(none)", ret);
  hegel_note (tc, note);

  if (g_fault_hit)
    HEGEL_ASSERT (ret != 0, "probe returned 0 although %s failed", g_fault_hit);
  else
    HEGEL_ASSERT (ret == 0, "probe failed (%d) without any injected fault", ret);

  if (ret == 0) {
    HEGEL_ASSERT (!g_pdev.dev.rpm_active, "device left runtime-active after probe");
    for (int k = 0; k < HSHIM_NPARENTS; k++)
      HEGEL_ASSERT (g_parent_clk[k].enable_count == 0,
                    "after probe, input %s enable count %d (should be suspended)",
                    g_parent_ids[k], g_parent_clk[k].enable_count);
  }

  hshim_devres_release_all (&g_pdev.dev);
  for (int k = 0; k < HSHIM_NPARENTS; k++) {
    HEGEL_ASSERT (g_parent_clk[k].enable_count == 0,
                  "%s: input %s left with enable count %d after devres release",
                  g_fault_hit ? g_fault_hit : "no fault", g_parent_ids[k],
                  g_parent_clk[k].enable_count);
    HEGEL_ASSERT (g_parent_clk[k].prepare_count == 0,
                  "%s: input %s left with prepare count %d after devres release",
                  g_fault_hit ? g_fault_hit : "no fault", g_parent_ids[k],
                  g_parent_clk[k].prepare_count);
  }
}

int main (void)
{
  hegel_run_test_n (test_probe_fault, 1000);
  return 0;
}
