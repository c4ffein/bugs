/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Sky1 audss gate ops (sky1_audss_clk_gate_endisable / _is_enabled):
** from any register content, a drawn sequence of enable/disable calls on
** one gate leaves is_enabled() equal to the last call (1 after enable, 0
** after disable), sets/clears exactly the gate's bit, and never changes
** any other bit of the register. */
#include "sky1_harness.h"

static int g_gate_idx[64];

static void test_gate_ops (hegel_testcase *tc)
{
  sky1_world_reset ();
  sky1_probe_ok ();
  int n = sky1_cfgs_with (SKY1_GATE, g_gate_idx);
  if (n == 0)
    hegel_health_fail ("no gate in the table");
  const struct composite_clk_cfg *cfg = &sky1_audss_clks[g_gate_idx[hegel_draw_int (tc, 0, n - 1)]];
  struct hshim_composite *c = sky1_clk (cfg->id);
  HEGEL_ASSERT (c && c->gate_hw, "%s: no gate component registered", cfg->name);
  sky1_draw_regs (tc);

  unsigned int off = (unsigned int) cfg->gate_cfg->offset;
  u32 bit = (u32) BIT (cfg->gate_cfg->shift);
  bool set_to_disable = cfg->gate_cfg->flags & CLK_GATE_SET_TO_DISABLE;
  int steps = hegel_draw_int (tc, 1, 8);
  for (int s = 0; s < steps; s++) {
    bool en = hegel_draw_bool (tc);
    u32 before = g_mmio[off / 4];
    if (en)
      HEGEL_ASSERT (c->gate_ops->enable (c->gate_hw) == 0, "%s: enable failed", cfg->name);
    else
      c->gate_ops->disable (c->gate_hw);
    u32 after = g_mmio[off / 4];
    HEGEL_ASSERT ((before & ~bit) == (after & ~bit),
                  "%s: %s changed bits outside bit %u: 0x%08x -> 0x%08x",
                  cfg->name, en ? "enable" : "disable", cfg->gate_cfg->shift, before, after);
    bool bit_set = after & bit;
    HEGEL_ASSERT (bit_set == (en != set_to_disable), "%s: after %s the gate bit is %d",
                  cfg->name, en ? "enable" : "disable", bit_set);
    int st = c->gate_ops->is_enabled (c->gate_hw);
    HEGEL_ASSERT (st == (en ? 1 : 0), "%s: is_enabled() = %d after %s",
                  cfg->name, st, en ? "enable" : "disable");
  }
}

int main (void)
{
  hegel_run_test_n (test_gate_ops, 1000);
  return 0;
}
