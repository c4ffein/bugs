/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Probe / remove / cpu hotplug of the meson DDR PMU (drivers/perf/amlogic
** meson_ddr_pmu_create, ddr_pmu_parse_dt, meson_ddr_pmu_remove,
** ddr_perf_offline_cpu), with one failure injected at a drawn step:
** ioremap of a DMC or the PLL resource, platform_get_irq, request_irq,
** cpuhp_setup_state_multi, cpuhp_state_add_instance_nocalls,
** perf_pmu_register.
** Properties:
**  - create returns 0 or exactly the injected error; on error nothing stays
**    registered (cpuhp states / instances / PMUs balanced back to 0);
**  - on success: ddr_reg[0..dmc_nr-1] and pll_reg are resources
**    0..dmc_nr-1 and dmc_nr, the irq handler is bound to the dmc_info,
**    the PMU is registered with the "meson_ddr_bw" name, cpu = current cpu;
**  - offlining the PMU's cpu migrates the context to another online cpu
**    (and offlining any other cpu changes nothing); with no other cpu
**    online the PMU stays put;
**  - remove() balances every registration. */
#include "h24_ddr.h"

static void test_create_remove (hegel_testcase *tc)
{
  const struct dmc_hw_info *hw = h_socs[hegel_draw_int (tc, 0, 2)];
  int step = hegel_draw_int (tc, 0, 7); /* 7 = no failure */
  int err = -hegel_draw_int (tc, 1, 133);
  int r, exp = 0, start_cpu = hegel_draw_int (tc, 0, 3);
  char note[96];

  h_cur_cpu = start_cpu;
  switch (step) {
  case 0: h_fail_ioremap_at = 0; exp = -ENOMEM; break;
  case 1: h_fail_ioremap_at = hw->dmc_nr; exp = -ENOMEM; break;
  case 2: h_irq_ret = err; exp = err; break;
  case 3: h_request_irq_ret = err; exp = err; break;
  case 4: h_cpuhp_setup_ret = err; exp = err; break;
  case 5: h_cpuhp_add_ret = err; exp = err; break;
  case 6: h_pmu_register_ret = err; exp = err; break;
  default: break;
  }
  snprintf (note, sizeof note, "failing step %d with %d, cpu %d", step, exp, start_cpu);
  hegel_note (tc, note);

  r = h_create (hw);
  HEGEL_ASSERT (r == exp, "create returned %d, expected %d", r, exp);
  if (r != 0) {
    HEGEL_ASSERT (h_cpuhp_states == 0 && h_cpuhp_instances == 0 && h_pmus_registered == 0,
                  "failed create left %d cpuhp states, %d instances, %d PMUs", h_cpuhp_states,
                  h_cpuhp_instances, h_pmus_registered);
    return;
  }
  {
    struct ddr_pmu *p = h_pmu ();
    int off, others;
    HEGEL_ASSERT (p != NULL, "drvdata not set");
    HEGEL_ASSERT (p->info.ddr_reg[0] == (void *) h_regs && p->info.pll_reg == (void *) &h_pll,
                  "register mapping");
    HEGEL_ASSERT (h_irq_handler == dmc_irq_handler && h_irq_dev_id == &p->info,
                  "irq handler / dev_id");
    HEGEL_ASSERT (p->name && strcmp (p->name, DDR_PERF_DEV_NAME) == 0, "name '%s'",
                  p->name ? p->name : "(null)");
    HEGEL_ASSERT (p->cpu == start_cpu, "pmu cpu %d, probed on %d", p->cpu, start_cpu);
    HEGEL_ASSERT (h_pmus_registered == 1 && h_cpuhp_instances == 1, "registrations");

    /* cpu hotplug */
    others = hegel_draw_bool (tc);
    h_online.bits[0] = others ? 0xf : (1UL << start_cpu);
    off = hegel_draw_bool (tc) ? start_cpu : (start_cpu + 1) % 4;
    h_cpuhp_teardown ((unsigned) off, h_cpuhp_node);
    if (off == start_cpu && others) {
      HEGEL_ASSERT (p->cpu != start_cpu && (h_online.bits[0] & (1UL << p->cpu)),
                    "pmu cpu %d after offlining %d", p->cpu, off);
      HEGEL_ASSERT (h_migrations == 1, "%d context migrations", h_migrations);
    } else {
      HEGEL_ASSERT (p->cpu == start_cpu && h_migrations == 0,
                    "offlining cpu %d moved the PMU from %d to %d", off, start_cpu, p->cpu);
    }
  }
  HEGEL_ASSERT (meson_ddr_pmu_remove (&h_pdev) == 0, "remove");
  HEGEL_ASSERT (h_cpuhp_states == 0 && h_cpuhp_instances == 0 && h_pmus_registered == 0,
                "after remove: %d cpuhp states, %d instances, %d PMUs", h_cpuhp_states,
                h_cpuhp_instances, h_pmus_registered);
}

int main (void)
{
  hegel_run_test_n (test_create_remove, 500);
  return 0;
}
