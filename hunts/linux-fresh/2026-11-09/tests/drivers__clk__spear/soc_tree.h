/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Properties of a whole SPEAr clock tree, as the SoC's init function builds
** it.  The including test defines SOC_NAME and soc_init(), which runs the
** SoC init on zeroed memory; main() here runs it once, then every test case
** (a forked child) inspects or mutates its own copy.
**
**  tree_names     every clock name is registered once (the clock framework
**                 refuses a second clock with the same name), every parent
**                 name a clock lists is a registered clock ("none" is a
**                 placeholder), no registration returned NULL/ERR (each
**                 result is handed to clk_register_clkdev), a mux can
**                 select each of its parents with its field width;
**  tree_overlap   no two clocks own overlapping bits of the same register
**                 (gate bits, mux/divider fields, synthesizer fields);
**  tree_tables    each synthesizer table is in ascending order of the rate
**                 its clock's determine_rate rounds over (what the tables'
**                 comments promise and clk_round_rate_index needs): aux,
**                 frac and gpt tables at any parent rate, vco tables in vco
**                 rate and pll tables in pll rate at the oscillator rates;
**  tree_set_rate  aux/frac/gpt: set_rate then recalc_rate == determine_rate;
**  tree_pll       each pll set the way the framework sets a
**                 CLK_SET_RATE_PARENT clock ends at the rate determine_rate
**                 promised. */
#ifndef SOC_TREE_H
#define SOC_TREE_H

struct claim { void *reg; u32 mask; };

static int clock_claims (struct clk *c, struct claim out[2])
{
  switch (c->kind) {
  case FW_GATE:
    if (!c->reg) return 0;
    out[0].reg = c->reg; out[0].mask = 1u << c->bit;
    return 1;
  case FW_MUX:
  case FW_DIVIDER:
    if (!c->reg) return 0;
    out[0].reg = c->reg; out[0].mask = ((1u << c->width) - 1) << c->shift;
    return 1;
  default:
    break;
  }
  switch (fw_spear_kind (c)) {
  case SP_AUX: {
    struct clk_aux *a = to_clk_aux (c->hw);
    out[0].reg = a->reg;
    out[0].mask = (a->masks->eq_sel_mask << a->masks->eq_sel_shift) |
                  (a->masks->xscale_sel_mask << a->masks->xscale_sel_shift) |
                  (a->masks->yscale_sel_mask << a->masks->yscale_sel_shift);
    return 1;
  }
  case SP_FRAC:
    out[0].reg = to_clk_frac (c->hw)->reg; out[0].mask = 0x1FFFF;
    return 1;
  case SP_GPT:
    out[0].reg = to_clk_gpt (c->hw)->reg; out[0].mask = 0xFFFF;
    return 1;
  case SP_VCO: {
    struct clk_vco *v = to_clk_vco (c->hw);
    out[0].reg = v->mode_reg; out[0].mask = PLL_MODE_MASK << PLL_MODE_SHIFT;
    out[1].reg = v->cfg_reg;
    out[1].mask = (PLL_DITH_FDBK_M_MASK << PLL_DITH_FDBK_M_SHIFT) |
                  (PLL_DIV_N_MASK << PLL_DIV_N_SHIFT);
    return 2;
  }
  case SP_PLL:
    out[0].reg = to_clk_pll (c->hw)->vco->cfg_reg;
    out[0].mask = PLL_DIV_P_MASK << PLL_DIV_P_SHIFT;
    return 1;
  default:
    return 0;
  }
}

static void tree_names (hegel_testcase *tc)
{
  HEGEL_ASSERT (fw_registry_full == 0, SOC_NAME ": registry too small for the tree");
  HEGEL_ASSERT (fw_clkdev_null == 0, SOC_NAME ": %d clk_register_* call(s) failed "
                "(NULL/ERR handed to clk_register_clkdev)", fw_clkdev_null);
  int i = hegel_draw_int (tc, 0, fw_nclks - 1);
  struct clk *c = fw_clks[i];
  hegel_note (tc, c->name);
  for (int j = 0; j < fw_nclks; j++)
    HEGEL_ASSERT (j == i || strcmp (fw_clks[j]->name, c->name) != 0,
                  SOC_NAME ": clock name \"%s\" registered twice", c->name);
  for (int k = 0; k < c->nparents; k++) {
    const char *p = c->parents[k];
    if (!p || strcmp (p, "none") == 0)
      continue;
    HEGEL_ASSERT (fw_find (p) != NULL, SOC_NAME ": clock \"%s\" names parent \"%s\", "
                  "which is never registered (orphan)", c->name, p);
  }
  if (c->kind == FW_MUX)
    HEGEL_ASSERT (c->width < 32 && (unsigned) c->nparents <= (1u << c->width),
                  SOC_NAME ": mux \"%s\" has %d parents but a %u-bit field", c->name,
                  c->nparents, c->width);
}

static void tree_overlap (hegel_testcase *tc)
{
  int i = hegel_draw_int (tc, 0, fw_nclks - 1);
  struct clk *c = fw_clks[i];
  hegel_note (tc, c->name);
  struct claim mine[2], theirs[2];
  int nm = clock_claims (c, mine);
  for (int j = 0; j < fw_nclks; j++) {
    if (j == i)
      continue;
    int nt = clock_claims (fw_clks[j], theirs);
    for (int a = 0; a < nm; a++)
      for (int b = 0; b < nt; b++)
        HEGEL_ASSERT (mine[a].reg != theirs[b].reg || (mine[a].mask & theirs[b].mask) == 0,
                      SOC_NAME ": \"%s\" (mask 0x%08x) and \"%s\" (mask 0x%08x) share bits "
                      "0x%08x of register +0x%lx", c->name, mine[a].mask,
                      fw_clks[j]->name, theirs[b].mask, mine[a].mask & theirs[b].mask,
                      (unsigned long) ((uintptr_t) mine[a].reg - (uintptr_t) soc_misc_base ()));
  }
}

static struct clk *draw_synth (hegel_testcase *tc, enum fw_spear *kind)
{
  enum fw_spear kinds[5] = { SP_AUX, SP_FRAC, SP_GPT, SP_VCO, SP_PLL };
  int avail[5], na = 0;
  for (int k = 0; k < 5; k++)
    if (fw_count_kind (kinds[k]) > 0)
      avail[na++] = k;
  if (na == 0) {
    hegel_health_fail (SOC_NAME ": no SPEAr synthesizer registered");
    return NULL;
  }
  enum fw_spear k = kinds[avail[hegel_draw_int (tc, 0, na - 1)]];
  struct clk *c = fw_nth_kind (k, hegel_draw_int (tc, 0, fw_count_kind (k) - 1));
  *kind = k;
  hegel_note (tc, c->name);
  return c;
}

static unsigned long draw_osc (hegel_testcase *tc)
{
  static const unsigned long oscs[] = { 24000000, 25000000, 30000000 };
  return oscs[hegel_draw_int (tc, 0, 2)];
}

static void tree_tables (hegel_testcase *tc)
{
  enum fw_spear k;
  struct clk *c = draw_synth (tc, &k);
  int n = fw_table_len (c);
  if (k == SP_VCO || k == SP_PLL) {
    unsigned long osc = draw_osc (tc);
    struct clk_vco *v = k == SP_VCO ? to_clk_vco (c->hw) : to_clk_pll (c->hw)->vco;
    for (int i = 0; i + 1 < n; i++) {
      unsigned long pa, pb;
      unsigned long va = pll_calc_rate (v->rtbl, osc, i, &pa);
      unsigned long vb = pll_calc_rate (v->rtbl, osc, i + 1, &pb);
      if (k == SP_PLL)
        HEGEL_ASSERT (pa <= pb, SOC_NAME ": %s table not ascending in pll rate: entry %d "
                      "%lu > entry %d %lu (osc %lu)", c->name, i, pa, i + 1, pb, osc);
      else
        HEGEL_ASSERT (va <= vb, SOC_NAME ": %s table not ascending in vco rate: entry %d "
                      "%lu > entry %d %lu (osc %lu); vco determine_rate/set_rate round "
                      "over it", c->name, i, va, i + 1, vb, osc);
    }
    return;
  }
  unsigned long prate = (unsigned long) hegel_draw_i64 (tc, 1000000, 1200000000);
  for (int i = 0; i + 1 < n; i++) {
    unsigned long a = fw_calc (c, prate, i), b = fw_calc (c, prate, i + 1);
    HEGEL_ASSERT (a <= b, SOC_NAME ": %s table not ascending: entry %d %lu > entry %d %lu "
                  "(parent %lu)", c->name, i, a, i + 1, b, prate);
  }
}

static void tree_set_rate (hegel_testcase *tc)
{
  enum fw_spear k;
  struct clk *c = draw_synth (tc, &k);
  if (k == SP_VCO || k == SP_PLL) {
    hegel_assume (tc, 0);
    return;
  }
  unsigned long prate = (unsigned long) hegel_draw_i64 (tc, 1000000, 1200000000);
  unsigned long drate = (unsigned long) hegel_draw_i64 (tc, 0, 1200000000);
  unsigned long bp = prate;
  unsigned long want = fw_determine (c, drate, &bp);
  c->ops->set_rate (c->hw, drate, prate);
  unsigned long got = c->ops->recalc_rate (c->hw, prate);
  HEGEL_ASSERT (got == want, SOC_NAME ": %s: determine_rate(%lu) = %lu, runs at %lu "
                "(parent %lu)", c->name, drate, want, got, prate);
}

static void tree_pll (hegel_testcase *tc)
{
  int npll = fw_count_kind (SP_PLL);
  if (npll == 0) {
    hegel_health_fail (SOC_NAME ": no pll registered");
    return;
  }
  struct clk *pll = fw_nth_kind (SP_PLL, hegel_draw_int (tc, 0, npll - 1));
  struct clk *vco = fw_parent (pll);
  HEGEL_ASSERT (vco && fw_spear_kind (vco) == SP_VCO, SOC_NAME ": %s parent is not its vco",
                pll->name);
  unsigned long osc = fw_rate (fw_parent (vco));
  hegel_assume (tc, osc != 0);
  int n = fw_table_len (pll);
  int start = hegel_draw_int (tc, 0, n - 1);
  vco->ops->set_rate (vco->hw, vco_calc_rate (vco->hw, osc, start), osc);
  struct clk_vco *v = to_clk_vco (vco->hw);
  unsigned long target_pll;
  int pick = hegel_draw_int (tc, 0, n);   /* n: an arbitrary rate */
  if (pick < n)
    pll_calc_rate (v->rtbl, osc, pick, &target_pll);
  else
    target_pll = (unsigned long) hegel_draw_i64 (tc, 0, 2000000000);
  char note[128];
  snprintf (note, sizeof note, "%s osc=%lu start=%d pick=%d drate=%lu", pll->name, osc,
            start, pick, target_pll);
  hegel_note (tc, note);

  unsigned long vco_cur = fw_rate (vco);
  unsigned long bp = vco_cur;
  unsigned long pll_cur = fw_rate (pll);
  unsigned long want = fw_determine (pll, target_pll, &bp);
  if (want == pll_cur)
    return;   /* clk_core_set_rate_nolock: already at the rate, nothing is set */
  unsigned long obp = osc;
  unsigned long vco_target = fw_determine (vco, bp, &obp);
  /* the framework re-rates the parent only when best_parent_rate differs */
  if (bp != vco_cur)
    vco->ops->set_rate (vco->hw, vco_target, osc);
  unsigned long vco_now = vco->ops->recalc_rate (vco->hw, osc);
  pll->ops->set_rate (pll->hw, want, vco_now);
  unsigned long got = pll->ops->recalc_rate (pll->hw, vco_now);
  HEGEL_ASSERT (got == want, SOC_NAME ": %s: determine_rate(%lu) = %lu at vco %lu, but after "
                "set_rate it runs at %lu (vco now %lu)", pll->name, target_pll, want, bp,
                got, vco_now);
}

int main (void)
{
  soc_init ();
  int rc = 0;
  rc |= hegel_run_test_result_n (tree_names, 500);
  rc |= hegel_run_test_result_n (tree_overlap, 500);
  rc |= hegel_run_test_result_n (tree_tables, 500);
  rc |= hegel_run_test_result_n (tree_set_rate, 1000);
  rc |= hegel_run_test_result_n (tree_pll, 1000);
  return rc;
}

#endif
