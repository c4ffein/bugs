/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* pinconf_generic_parse_dt_config error paths: one drawn allocation fails
** (the temporary config array, the per-table "seen" bitmap in parse_fw_cfg,
** the final kmemdup).  The parse must then return -ENOMEM (or succeed if
** the failing allocation was not needed), never crash, and leave nothing
** allocated; when it succeeds its result is the model's.  A NULL
** dereference on a failed allocation is a crash, which hegel-c reports. */
#include "pc_dt_harness.h"

static void test_failalloc (hegel_testcase *tc)
{
  struct device_node *np;
  struct pc_prop_plan dt_plan[64], c_plan[PC_MAX_CUSTOM];
  struct pc_custom custom;
  struct pc_dt_ctl ctl;
  struct pc_expect e;
  unsigned long *configs = NULL;
  unsigned int nconfigs = 0;
  int ret, i;
  char buf[160];

  pc_world_reset ();
  np = pc_node_new (tc, "spi0-pins");
  pc_draw_custom (tc, &custom, PC_MAX_CUSTOM);
  pc_draw_props (tc, np, dt_params, PC_NDT, dt_plan, 20);
  pc_draw_props (tc, np, custom.params, custom.n, c_plan, 1);
  pc_dt_ctl_init (&ctl, &custom);
  pc_model_parse (dt_plan, &custom, c_plan, &e);

  pc_w.fail_at = hegel_draw_int (tc, 1, 5);
  snprintf (buf, sizeof buf, "allocation #%d fails; %d custom params; model ret %d, %d configs",
            pc_w.fail_at, custom.n, e.ret, e.n);
  hegel_note (tc, buf);

  ret = pinconf_generic_parse_dt_config (np, &ctl.pctldev, &configs, &nconfigs);
  snprintf (buf, sizeof buf, "returned %d after %d allocations (failed: #%d)", ret, pc_w.allocs,
            pc_w.failed_alloc);
  hegel_note (tc, buf);

  if (pc_w.failed_alloc) {
    HEGEL_ASSERT (ret == -ENOMEM || ret == e.ret,
                  "allocation #%d failed but parse returned %d", pc_w.failed_alloc, ret);
  } else {
    HEGEL_ASSERT (ret == e.ret, "parse returned %d, model %d", ret, e.ret);
  }
  if (ret == 0 && !pc_w.failed_alloc) {
    HEGEL_ASSERT ((int) nconfigs == e.n, "%u configs, expected %d", nconfigs, e.n);
    for (i = 0; i < e.n; i++)
      HEGEL_ASSERT (pinconf_to_config_param (configs[i]) == e.param[i], "config %d param", i);
  }
  if (ret == 0)
    kfree (configs);
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations leaked after a failed allocation #%d (ret %d)",
                pc_w.live, pc_w.failed_alloc, ret);
}

int main (void)
{
  hegel_run_test_n (test_failalloc, 1000);
  return 0;
}
