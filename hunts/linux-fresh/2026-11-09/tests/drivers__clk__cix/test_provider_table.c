/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The clock provider a successful probe registers (of_clk_hw_onecell_get
** over priv->clk_data), against the dt-bindings ids:
**   - for a drawn cell index: below SKY1_AUDSS_NUM_CLKS it resolves to a
**     registered clk_hw (never NULL: a hole means a binding id no table
**     entry fills, or two entries with the same id), at or above it the
**     lookup fails;
**   - the clock at that id has the table entry's name and parent count;
**   - two distinct drawn ids resolve to distinct clocks;
**   - the entry's mux field can encode every parent index (mux_table[i] or
**     i fits in the field's width), and every field lies inside 32 bits. */
#include "sky1_harness.h"

static const struct composite_clk_cfg *cfg_for_id (unsigned int id)
{
  for (int i = 0; i < SKY1_NCFG; i++)
    if (sky1_audss_clks[i].id == id)
      return &sky1_audss_clks[i];
  return NULL;
}

static void test_cells (hegel_testcase *tc)
{
  sky1_world_reset ();
  sky1_probe_ok ();
  HEGEL_ASSERT (g_provider_get == of_clk_hw_onecell_get, "unexpected provider callback");
  HEGEL_ASSERT (g_provider_data->num == SKY1_AUDSS_NUM_CLKS, "provider num %u, expected %d",
                g_provider_data->num, SKY1_AUDSS_NUM_CLKS);

  unsigned int a = (unsigned int) hegel_draw_int (tc, 0, SKY1_AUDSS_NUM_CLKS + 8);
  unsigned int b = (unsigned int) hegel_draw_int (tc, 0, SKY1_AUDSS_NUM_CLKS - 1);
  struct of_phandle_args spec = { .args_count = 1 };
  spec.args[0] = a;
  struct clk_hw *hw = g_provider_get (&spec, g_provider_data);
  if (a >= SKY1_AUDSS_NUM_CLKS) {
    HEGEL_ASSERT (IS_ERR (hw), "cell %u beyond the table resolved to a clock", a);
    return;
  }
  HEGEL_ASSERT (hw != NULL && !IS_ERR (hw), "cell %u resolves to %s", a,
                hw ? "an error" : "NULL (no table entry filled this binding id)");
  struct hshim_composite *c = container_of (hw, struct hshim_composite, hw);

  const struct composite_clk_cfg *cfg = cfg_for_id (a);
  if (cfg) {
    HEGEL_ASSERT (strcmp (c->core.name, cfg->name) == 0, "cell %u is %s, table says %s",
                  a, c->core.name, cfg->name);
    HEGEL_ASSERT (c->core.num_parents == (unsigned int) cfg->num_parents,
                  "%s registered with %u parents, table has %d", cfg->name,
                  c->core.num_parents, cfg->num_parents);
    if (cfg->mux_cfg->offset >= 0) {
      u32 mask = (u32) (BIT (cfg->mux_cfg->width) - 1);
      HEGEL_ASSERT (cfg->mux_cfg->shift + cfg->mux_cfg->width <= 32, "%s mux field past bit 31",
                    cfg->name);
      for (int i = 0; i < cfg->num_parents; i++) {
        u32 enc = cfg->mux_table ? cfg->mux_table[i] : (u32) i;
        HEGEL_ASSERT (enc <= mask, "%s: parent %d encoding %u does not fit the %u-bit field",
                      cfg->name, i, enc, cfg->mux_cfg->width);
      }
    }
    if (cfg->div_cfg->offset >= 0)
      HEGEL_ASSERT (cfg->div_cfg->shift + cfg->div_cfg->width <= 32,
                    "%s divider field past bit 31", cfg->name);
    if (cfg->gate_cfg->offset >= 0)
      HEGEL_ASSERT (cfg->gate_cfg->shift < 32, "%s gate bit past 31", cfg->name);
  } else {
    HEGEL_ASSERT (c->fixed, "cell %u (%s) is neither a table entry nor a fixed factor",
                  a, c->core.name);
  }

  if (b != a) {
    spec.args[0] = b;
    struct clk_hw *hw2 = g_provider_get (&spec, g_provider_data);
    HEGEL_ASSERT (hw2 != hw, "cells %u and %u resolve to the same clock %s", a, b, c->core.name);
  }
}

int main (void)
{
  hegel_run_test_n (test_cells, 500);
  return 0;
}
