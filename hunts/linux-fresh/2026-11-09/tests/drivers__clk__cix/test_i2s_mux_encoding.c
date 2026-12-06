/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Sibling consistency of the ten I2S muxes (audss_i2s0..9): they have the
** same parent list ("audio_clk0", "audio_clk2"), the same 2-bit field
** width in the same register, and the same parent clocks, so selecting
** parent k must write the same field value on every one of them.
** Checked through the driver's ops: set_parent(k) on two drawn I2S muxes,
** compare the field values written.
**
** From reading: i2s3 and i2s4 carry mux table {0, 2} (audio_clk2 = field
** value 2) while the other eight have no table (audio_clk2 = field value
** 1).  One of the two encodings is wrong for the hardware, so either eight
** I2S controllers or two of them select the wrong source for
** "audio_clk2".  Expected red until the datasheet says which. */
#include "sky1_harness.h"

static int g_i2s[16];
static int g_n_i2s;

static void find_i2s (void)
{
  g_n_i2s = 0;
  for (int i = 0; i < SKY1_NCFG; i++) {
    const struct composite_clk_cfg *c = &sky1_audss_clks[i];
    if (c->id >= CLK_I2S0 && c->id <= CLK_I2S9 && c->mux_cfg->offset >= 0)
      g_i2s[g_n_i2s++] = i;
  }
}

static u32 written_field (const struct composite_clk_cfg *cfg, int k)
{
  struct hshim_composite *c = sky1_clk (cfg->id);
  HEGEL_ASSERT (c && c->mux_hw, "%s: no mux registered", cfg->name);
  c->mux_ops->set_parent (c->mux_hw, (u8) k);
  return (g_mmio[cfg->mux_cfg->offset / 4] >> cfg->mux_cfg->shift)
         & (u32) (BIT (cfg->mux_cfg->width) - 1);
}

static void test_siblings (hegel_testcase *tc)
{
  sky1_world_reset ();
  sky1_probe_ok ();
  find_i2s ();
  if (g_n_i2s < 2)
    hegel_health_fail ("fewer than two I2S muxes in the table");
  const struct composite_clk_cfg *x = &sky1_audss_clks[g_i2s[hegel_draw_int (tc, 0, g_n_i2s - 1)]];
  const struct composite_clk_cfg *y = &sky1_audss_clks[g_i2s[hegel_draw_int (tc, 0, g_n_i2s - 1)]];
  hegel_assume (tc, x != y);
  HEGEL_ASSERT (x->num_parents == y->num_parents, "%s and %s differ in parent count",
                x->name, y->name);
  int k = hegel_draw_int (tc, 0, x->num_parents - 1);
  HEGEL_ASSERT (strcmp (x->parent_names[k], y->parent_names[k]) == 0,
                "%s parent %d is %s, %s parent %d is %s", x->name, k, x->parent_names[k],
                y->name, k, y->parent_names[k]);
  u32 vx = written_field (x, k);
  u32 vy = written_field (y, k);
  HEGEL_ASSERT (vx == vy, "selecting %s writes %u on %s but %u on %s",
                x->parent_names[k], vx, x->name, vy, y->name);
}

int main (void)
{
  hegel_run_test_n (test_siblings, 300);
  return 0;
}
