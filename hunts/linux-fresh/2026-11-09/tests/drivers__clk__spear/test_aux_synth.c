/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Auxiliary synthesizer (clk-aux-synth.c): for any rate table, register
** layout (the default masks or the SPEAr13xx I2S ones), parent rate and
** requested rate,
**   - set_rate(drate) then recalc_rate() gives exactly what determine_rate
**     (drate) promised (calc_rate and the register encoding agree, EQ1
**     "Fout = Fin*X/Y/2" vs EQ2 "Fout = Fin*X/Y" included);
**   - set_rate leaves every register bit outside the eq/x/y fields alone
**     (the gate's enable bit lives in the same register);
**   - set_rate is idempotent. */
#include "spear_fw.h"

static const struct aux_clk_masks layouts[3] = {
  { .eq_sel_mask = AUX_EQ_SEL_MASK, .eq_sel_shift = AUX_EQ_SEL_SHIFT,
    .eq1_mask = AUX_EQ1_SEL, .eq2_mask = AUX_EQ2_SEL,
    .xscale_sel_mask = AUX_XSCALE_MASK, .xscale_sel_shift = AUX_XSCALE_SHIFT,
    .yscale_sel_mask = AUX_YSCALE_MASK, .yscale_sel_shift = AUX_YSCALE_SHIFT,
    .enable_bit = AUX_SYNT_ENB },
  /* SPEAr1310/1340 i2s prescaler 1 */
  { .eq_sel_mask = AUX_EQ_SEL_MASK, .eq_sel_shift = 3,
    .eq1_mask = AUX_EQ1_SEL, .eq2_mask = AUX_EQ2_SEL,
    .xscale_sel_mask = 0xFF, .xscale_sel_shift = 12,
    .yscale_sel_mask = 0xFF, .yscale_sel_shift = 4 },
  /* SPEAr1310/1340 i2s sclk */
  { .eq_sel_mask = AUX_EQ_SEL_MASK, .eq_sel_shift = 21,
    .eq1_mask = AUX_EQ1_SEL, .eq2_mask = AUX_EQ2_SEL,
    .xscale_sel_mask = 0x1F, .xscale_sel_shift = 27,
    .yscale_sel_mask = 0x1F, .yscale_sel_shift = 22,
    .enable_bit = 20 },
};

static DEFINE_SPINLOCK (test_lock);
static u32 synth_reg;

static void test_aux (hegel_testcase *tc)
{
  fw_reset ();
  int lay = hegel_draw_int (tc, 0, 2);
  const struct aux_clk_masks *m = &layouts[lay];
  int n = hegel_draw_int (tc, 1, 12);
  struct aux_rate_tbl *t = hegel_alloc (tc, n * sizeof *t);
  for (int i = 0; i < n; i++) {
    t[i].xscale = (u16) hegel_draw_int (tc, 1, (int) m->xscale_sel_mask);
    t[i].yscale = (u16) hegel_draw_int (tc, 1, (int) m->yscale_sel_mask);
    t[i].eq = (u8) hegel_draw_int (tc, 0, 1);
  }
  unsigned long prate = (unsigned long) hegel_draw_i64 (tc, 0, 1500000000);
  unsigned long drate = (unsigned long) hegel_draw_i64 (tc, 0, 1500000000);
  synth_reg = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  char note[128];
  snprintf (note, sizeof note, "layout=%d n=%d prate=%lu drate=%lu reg=0x%x", lay, n,
            prate, drate, synth_reg);
  hegel_note (tc, note);

  fw_fixed_parent (prate);
  struct clk *c = clk_register_aux ("aux_syn_clk", lay == 1 ? NULL : "aux_syn_gclk",
                                    "fw_parent_clk", 0, &synth_reg, lay ? m : NULL, t,
                                    (u8) n, &test_lock, NULL);
  HEGEL_ASSERT (!IS_ERR_OR_NULL (c), "clk_register_aux failed");

  u32 fields = (m->eq_sel_mask << m->eq_sel_shift) |
               (m->xscale_sel_mask << m->xscale_sel_shift) |
               (m->yscale_sel_mask << m->yscale_sel_shift);
  u32 before = synth_reg;

  unsigned long bp = prate;
  unsigned long want = fw_determine (c, drate, &bp);
  c->ops->set_rate (c->hw, drate, prate);
  u32 after = synth_reg;
  unsigned long got = c->ops->recalc_rate (c->hw, prate);

  HEGEL_ASSERT (got == want, "determine_rate promised %lu, hardware runs at %lu", want, got);
  HEGEL_ASSERT ((after & ~fields) == (before & ~fields),
                "bits outside the synth fields changed: 0x%x -> 0x%x", before, after);
  c->ops->set_rate (c->hw, drate, prate);
  HEGEL_ASSERT (synth_reg == after, "set_rate not idempotent: 0x%x then 0x%x", after, synth_reg);
  HEGEL_ASSERT (fw_warns == 0, "WARN at %s:%d", fw_warn_file, fw_warn_line);
}

int main (void)
{
  hegel_run_test_n (test_aux, 1000);
  return 0;
}
