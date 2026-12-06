/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* PLL1443x spread spectrum (drivers/clk/imx/clk-pll14xx.c,
** clk_pll1443x_set_spread_spectrum -> __clk_pll1443x_set_spread_spectrum).
**
** For drawn current dividers, parent rate, and a drawn spread-spectrum
** request (method, modulation frequency, spread <= 10000 permyriad, the
** core's limit), properties (model, from the code's own comments):
**  - returns 0 and writes SSCG_CTRL once; bits outside SSCG_ENABLE,
**    MFREQ_CTL, MRAT_CTL and SEL_PF keep their old value;
**  - with mfr = parent / (modfreq * p * 32) and
**    mrr = spread * m * 64 / (10000 * mfr) (integer division), modulation
**    is enabled iff the method is centre / up / down, modfreq, parent and p
**    are non-zero, 1 <= mfr <= 255 and 1 <= mrr <= 63; then MFREQ = mfr,
**    MRAT = mrr, SEL_PF = 2 / 1 / 0 for centre / up / down;
**  - otherwise SSCG_ENABLE, MFREQ, MRAT and SEL_PF are all cleared;
**  - the dividers are not touched. */
#include "tpll_common.h"

static void test_pll1443x_ssc (hegel_testcase * tc)
{
  char buf[200];
  int m, p, s, k;
  tpll_reset_model ();
  tpll_draw_dividers (tc, &m, &p, &s, &k);
  if (hegel_draw_int (tc, 0, 7) == 0) {           /* sometimes a zero PDIV field */
    p = 0;
    PM.reg[R_DIV0] &= ~PDIV_MASK;
  }
  PM.reg[R_GNRL] = RST_MASK;
  PM.reg[R_SSCG] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffULL);
  shim_parent_rate = hegel_draw_int (tc, 0, 3) == 0 ? 0 : tpll_draw_prate (tc);
  struct clk_spread_spectrum conf;
  static const enum clk_ssc_method meth[] = { CLK_SPREAD_NO, CLK_SPREAD_CENTER, CLK_SPREAD_UP,
                                              CLK_SPREAD_DOWN };
  conf.method = meth[hegel_draw_int (tc, 0, 3)];
  conf.modfreq_hz = hegel_draw_int (tc, 0, 3) == 0 ? 0 : (u32) hegel_draw_int (tc, 1, 200000);
  conf.spread_bp = (u32) hegel_draw_int (tc, 0, 10000);
  u32 old = PM.reg[R_SSCG], div0 = PM.reg[R_DIV0], div1 = PM.reg[R_DIV1];
  snprintf (buf, sizeof buf, "m %d p %d, parent %lu, method %d modfreq %u spread %u, SSCG 0x%08x",
            m, p, shim_parent_rate, (int) conf.method, conf.modfreq_hz, conf.spread_bp, old);
  hegel_note (tc, buf);

  struct clk_hw * hw = tpll_register (&imx_1443x_pll);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = tpll_ops (hw);
  HEGEL_ASSERT (ops->set_spread_spectrum, "no set_spread_spectrum op");
  unsigned nlog0 = PM.nlog;
  int r = ops->set_spread_spectrum (hw, &conf);
  HEGEL_ASSERT (r == 0, "returned %d", r);

  unsigned i, nsscg = 0;
  for (i = nlog0; i < PM.nlog && i < TPLL_LOG; i++)
    if (PM.log_reg[i] == R_SSCG) nsscg++;
  HEGEL_ASSERT (nsscg == 1, "SSCG_CTRL written %u times", nsscg);
  HEGEL_ASSERT (PM.reg[R_DIV0] == div0 && PM.reg[R_DIV1] == div1, "dividers changed");

  u32 fields = SSCG_ENABLE | MFREQ_CTL_MASK | MRAT_CTL_MASK | SEL_PF_MASK;
  u32 now = PM.reg[R_SSCG];
  HEGEL_ASSERT ((now & ~fields) == (old & ~fields), "unrelated SSCG bits changed: 0x%08x -> "
                "0x%08x", old, now);
  int on = conf.method != CLK_SPREAD_NO && conf.modfreq_hz && shim_parent_rate && p;
  uint64_t mfr = 0, mrr = 0;
  if (on) {
    mfr = (uint64_t) shim_parent_rate / ((uint64_t) conf.modfreq_hz * (uint64_t) p * 32);
    on = mfr >= 1 && mfr <= 255;
  }
  if (on) {
    mrr = ((uint64_t) conf.spread_bp * (uint64_t) m * 64) / (10000 * mfr);
    on = mrr >= 1 && mrr <= 63;
  }
  if (on) {
    u32 sel = conf.method == CLK_SPREAD_CENTER ? 2 : conf.method == CLK_SPREAD_UP ? 1 : 0;
    HEGEL_ASSERT ((now & SSCG_ENABLE) && FIELD_GET (MFREQ_CTL_MASK, now) == mfr
                  && FIELD_GET (MRAT_CTL_MASK, now) == mrr && FIELD_GET (SEL_PF_MASK, now) == sel,
                  "SSCG 0x%08x, expected enable mfr %llu mrr %llu sel %u", now,
                  (unsigned long long) mfr, (unsigned long long) mrr, sel);
  } else {
    HEGEL_ASSERT ((now & fields) == 0, "SSC should be off: SSCG 0x%08x", now);
  }
  tpll_free (hw);
}

int main (void)
{
  hegel_run_test_n (test_pll1443x_ssc, 1000);
  return 0;
}
