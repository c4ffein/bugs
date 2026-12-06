/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Sky1 audss mux ops (sky1_audss_clk_mux_set_parent / _get_parent):
**   1. set_parent(i) then get_parent() == i for every valid parent index,
**      the field holds the documented encoding (mux_table[i] or i), and no
**      bit outside the mux field changes;
**   2. for any register content, get_parent() is either a valid index
**      whose encoding is the field value, or out of range only when the
**      field holds no valid encoding. */
#include "sky1_harness.h"

static int g_mux_idx[64];
static int g_n_mux;

static void test_set_get (hegel_testcase *tc)
{
  sky1_world_reset ();
  sky1_draw_regs (tc);
  sky1_probe_ok ();
  g_n_mux = sky1_cfgs_with (SKY1_MUX, g_mux_idx);
  if (g_n_mux == 0)
    hegel_health_fail ("no mux in the table");

  const struct composite_clk_cfg *cfg = &sky1_audss_clks[g_mux_idx[hegel_draw_int (tc, 0, g_n_mux - 1)]];
  struct hshim_composite *c = sky1_clk (cfg->id);
  HEGEL_ASSERT (c && c->mux_hw, "%s: no mux component registered", cfg->name);

  /* registers drawn again after probe: whatever the hardware holds */
  sky1_draw_regs (tc);
  unsigned int off = (unsigned int) cfg->mux_cfg->offset;
  u32 field = (u32) ((BIT (cfg->mux_cfg->width) - 1) << cfg->mux_cfg->shift);
  u32 before = g_mmio[off / 4];
  int idx = hegel_draw_int (tc, 0, cfg->num_parents - 1);

  char note[160];
  snprintf (note, sizeof note, "%s: reg 0x%x = 0x%08x, set_parent(%d)", cfg->name, off, before, idx);
  hegel_note (tc, note);

  int r = c->mux_ops->set_parent (c->mux_hw, (u8) idx);
  HEGEL_ASSERT (r == 0, "%s: set_parent(%d) returned %d", cfg->name, idx, r);
  u32 after = g_mmio[off / 4];
  HEGEL_ASSERT ((before & ~field) == (after & ~field),
                "%s: set_parent changed bits outside its field: 0x%08x -> 0x%08x (field 0x%08x)",
                cfg->name, before, after, field);
  u32 want = cfg->mux_table ? cfg->mux_table[idx] : (u32) idx;
  u32 got_val = (after & field) >> cfg->mux_cfg->shift;
  HEGEL_ASSERT (got_val == want, "%s: index %d encoded as %u, expected %u",
                cfg->name, idx, got_val, want);
  u8 back = c->mux_ops->get_parent (c->mux_hw);
  HEGEL_ASSERT (back == idx, "%s: set_parent(%d) then get_parent() = %u", cfg->name, idx, back);
}

static void test_decode_any (hegel_testcase *tc)
{
  sky1_world_reset ();
  sky1_probe_ok ();
  g_n_mux = sky1_cfgs_with (SKY1_MUX, g_mux_idx);
  const struct composite_clk_cfg *cfg = &sky1_audss_clks[g_mux_idx[hegel_draw_int (tc, 0, g_n_mux - 1)]];
  struct hshim_composite *c = sky1_clk (cfg->id);
  HEGEL_ASSERT (c && c->mux_hw, "%s: no mux component registered", cfg->name);

  sky1_draw_regs (tc);
  unsigned int off = (unsigned int) cfg->mux_cfg->offset;
  u32 val = (g_mmio[off / 4] >> cfg->mux_cfg->shift) & (u32) (BIT (cfg->mux_cfg->width) - 1);
  u8 idx = c->mux_ops->get_parent (c->mux_hw);

  int valid = -1;
  for (int i = 0; i < cfg->num_parents; i++) {
    u32 enc = cfg->mux_table ? cfg->mux_table[i] : (u32) i;
    if (enc == val) { valid = i; break; }
  }
  if (valid >= 0)
    HEGEL_ASSERT (idx == valid, "%s: field %u encodes parent %d but get_parent() = %u",
                  cfg->name, val, valid, idx);
  else
    HEGEL_ASSERT (idx >= cfg->num_parents,
                  "%s: field %u is no valid encoding but get_parent() = %u (a real parent)",
                  cfg->name, val, idx);
}

int main (void)
{
  hegel_run_test_n (test_set_get, 1000);
  hegel_run_test_n (test_decode_any, 1000);
  return 0;
}
