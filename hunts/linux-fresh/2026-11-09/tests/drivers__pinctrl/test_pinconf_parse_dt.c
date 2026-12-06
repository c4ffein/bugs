/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* pinconf_generic_parse_dt_config against a model of its contract: a node
** with any subset of the generic properties (boolean, one cell, a too-short
** value, two cells) and of a driver's custom properties (cells or string
** choices) parses to exactly one config per present property, in table
** order, param in the low byte and the value (first cell / default / string
** index) as argument; a generic parameter given twice (input-enable +
** input-disable, output-high + output-low, ...) is -EINVAL; an unknown
** string choice is -ENOENT; nothing found is (NULL, 0, ret 0).  Every
** allocation is freed (kfree(configs) brings the live count back to 0).
** A separate assert checks that a DT value is stored unchanged when it does
** not fit the packed format's 24-bit argument (the parser should reject it
** rather than silently truncate, e.g. input-debounce-ns = 20000000). */
#include "pc_dt_harness.h"

static void test_parse (hegel_testcase *tc)
{
  struct device_node *np;
  struct pc_prop_plan dt_plan[64], c_plan[PC_MAX_CUSTOM];
  struct pc_custom custom;
  struct pc_dt_ctl ctl;
  struct pc_expect e;
  unsigned long *configs = (unsigned long *) 0x1;   /* must be overwritten */
  unsigned int nconfigs = 12345;
  bool with_pctldev;
  int ret, i;
  char buf[256];

  pc_world_reset ();
  np = pc_node_new (tc, "uart0-pins");
  with_pctldev = hegel_draw_bool (tc);
  pc_draw_custom (tc, &custom, with_pctldev ? PC_MAX_CUSTOM : 0);
  pc_draw_props (tc, np, dt_params, PC_NDT, dt_plan, 30);
  pc_draw_props (tc, np, custom.params, custom.n, c_plan, 1);
  pc_dt_ctl_init (&ctl, &custom);
  pc_model_parse (dt_plan, &custom, c_plan, &e);

  {
    int n = snprintf (buf, sizeof buf, "props:");
    struct property *p;
    for (p = np->properties; p && n < (int) sizeof buf - 40; p = p->next)
      n += snprintf (buf + n, sizeof buf - n, " %s[%d]", p->name, p->length);
    hegel_note (tc, buf);
  }

  ret = pinconf_generic_parse_dt_config (np, with_pctldev ? &ctl.pctldev : NULL, &configs,
                                         &nconfigs);
  snprintf (buf, sizeof buf, "ret %d (model %d), %u configs (model %d)", ret, e.ret,
            ret == 0 ? nconfigs : 0, e.n);
  hegel_note (tc, buf);

  HEGEL_ASSERT (ret == e.ret, "parse returned %d, the contract says %d", ret, e.ret);
  if (ret == 0) {
    HEGEL_ASSERT ((int) nconfigs == e.n, "%u configs, expected %d", nconfigs, e.n);
    if (e.n == 0)
      HEGEL_ASSERT (configs == NULL, "no config found but configs = %p", (void *) configs);
    for (i = 0; i < e.n; i++) {
      HEGEL_ASSERT (pinconf_to_config_param (configs[i]) == e.param[i],
                    "config %d: param %u, expected %u", i,
                    (unsigned) pinconf_to_config_param (configs[i]), e.param[i]);
      if (e.val[i] <= 0xffffff)
        HEGEL_ASSERT (pinconf_to_config_argument (configs[i]) == e.val[i],
                      "config %d (param %u): argument %u, expected %u", i, e.param[i],
                      pinconf_to_config_argument (configs[i]), e.val[i]);
    }
    for (i = 0; i < e.n; i++)
      if (e.val[i] > 0xffffff)
        HEGEL_ASSERT (pinconf_to_config_argument (configs[i]) == e.val[i],
                      "param %u: DT value %u (> 24 bits) silently stored as %u", e.param[i],
                      e.val[i], pinconf_to_config_argument (configs[i]));
    kfree (configs);
  }
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations leaked (ret %d)", pc_w.live, ret);
  HEGEL_ASSERT (pc_w.warns == 0, "WARN: %s", pc_w.warn_site);
}

int main (void)
{
  hegel_run_test_n (test_parse, 2000);
  return 0;
}
