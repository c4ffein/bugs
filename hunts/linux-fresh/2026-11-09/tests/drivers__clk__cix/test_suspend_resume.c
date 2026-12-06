/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Runtime PM of the Sky1 audss CRU (sky1_audss_clk_runtime_suspend /
** _resume), over 1..4 drawn suspend/resume cycles:
**   - after suspend: the four input clocks are disabled (enable count 0)
**     and the NoC reset is asserted;
**   - the block then loses power (every register replaced by a drawn
**     value);
**   - after resume: the input clocks are enabled once each, the reset is
**     deasserted, and EVERY register holding a field of any clock in the
**     driver's table reads back what it held before suspend (the save list
**     must cover every offset the clock table uses);
**   - the observable state of every registered clock is restored. */
#include "sky1_harness.h"

static bool offset_in_save_list (int off)
{
  for (size_t i = 0; i < ARRAY_SIZE (sky1_reg_save); i++)
    if ((int) sky1_reg_save[i][0] == off)
      return true;
  return false;
}

static void test_cycles (hegel_testcase *tc)
{
  static struct sky1_obs obs[SKY1_AUDSS_NUM_CLKS];
  static u32 saved[HSHIM_MMIO_BYTES / 4];

  sky1_world_reset ();
  sky1_draw_regs (tc);
  sky1_probe_ok ();
  struct device *dev = &g_pdev.dev;
  HEGEL_ASSERT (!dev->rpm_active, "device still active after probe's put_sync");
  for (int k = 0; k < HSHIM_NPARENTS; k++)
    HEGEL_ASSERT (g_parent_clk[k].enable_count == 0,
                  "input clock %s enabled %d times while suspended after probe",
                  g_parent_ids[k], g_parent_clk[k].enable_count);

  int cycles = hegel_draw_int (tc, 1, 4);
  for (int cyc = 0; cyc < cycles; cyc++) {
    /* a consumer wakes the provider and programs it */
    HEGEL_ASSERT (hshim_pm_runtime_get_sync (dev) == 0, "runtime resume failed");
    for (int k = 0; k < HSHIM_NPARENTS; k++)
      HEGEL_ASSERT (g_parent_clk[k].enable_count == 1, "input %s enable count %d after resume",
                    g_parent_ids[k], g_parent_clk[k].enable_count);
    HEGEL_ASSERT (!g_rst.asserted, "NoC reset still asserted after resume");
    sky1_draw_regs (tc);
    memcpy (saved, g_mmio, sizeof saved);
    for (unsigned int id = 0; id < SKY1_AUDSS_NUM_CLKS; id++) {
      struct hshim_composite *o = sky1_clk (id);
      if (o)
        obs[id] = sky1_observe (o);
    }

    HEGEL_ASSERT (pm_runtime_put_sync (dev) == 0, "runtime suspend failed");
    HEGEL_ASSERT (!dev->rpm_active, "device active after put_sync to 0");
    for (int k = 0; k < HSHIM_NPARENTS; k++)
      HEGEL_ASSERT (g_parent_clk[k].enable_count == 0, "input %s enable count %d after suspend",
                    g_parent_ids[k], g_parent_clk[k].enable_count);
    HEGEL_ASSERT (g_rst.asserted, "NoC reset not asserted after suspend");

    /* power loss */
    for (size_t i = 0; i < ARRAY_SIZE (g_mmio); i++)
      g_mmio[i] = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);

    HEGEL_ASSERT (hshim_pm_runtime_get_sync (dev) == 0, "runtime resume failed");
    for (int i = 0; i < SKY1_NCFG; i++) {
      const struct composite_clk_cfg *cfg = &sky1_audss_clks[i];
      int offs[3] = { cfg->mux_cfg->offset, cfg->div_cfg->offset, cfg->gate_cfg->offset };
      for (int j = 0; j < 3; j++) {
        if (offs[j] < 0)
          continue;
        HEGEL_ASSERT (offset_in_save_list (offs[j]),
                      "%s uses register 0x%x, which suspend does not save", cfg->name, offs[j]);
        HEGEL_ASSERT (g_mmio[offs[j] / 4] == saved[offs[j] / 4],
                      "cycle %d: %s register 0x%x = 0x%08x after resume, 0x%08x before suspend",
                      cyc, cfg->name, offs[j], g_mmio[offs[j] / 4], saved[offs[j] / 4]);
      }
    }
    for (unsigned int id = 0; id < SKY1_AUDSS_NUM_CLKS; id++) {
      struct hshim_composite *o = sky1_clk (id);
      if (!o)
        continue;
      struct sky1_obs now = sky1_observe (o);
      HEGEL_ASSERT (now.enabled == obs[id].enabled && now.parent == obs[id].parent
                    && now.rate == obs[id].rate,
                    "cycle %d: %s state not restored by resume", cyc, o->core.name);
    }
    HEGEL_ASSERT (pm_runtime_put_sync (dev) == 0, "runtime suspend failed");
  }
}

int main (void)
{
  hegel_run_test_n (test_cycles, 500);
  return 0;
}
