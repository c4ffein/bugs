/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* PLL14xx prepare / unprepare / is_prepared and registration
** (drivers/clk/imx/clk-pll14xx.c) on the register model, PLL always able
** to lock (after a drawn number of polls).
**
** Properties (model):
**  - registration clears BYPASS in GNRL_CTL and changes no other bit;
**  - is_prepared is exactly "RST (bit 9) is set";
**  - prepare returns 0; afterwards RST is set and BYPASS clear; when RST was
**    already set it writes nothing;
**  - unprepare clears RST and changes no other bit;
**  - over a drawn sequence of prepare / unprepare / is_prepared, the model
**    "prepared" state (from those calls) matches is_prepared, and the
**    divider registers never change. */
#include "tpll_common.h"

static void test_pll14xx_prepare (hegel_testcase * tc)
{
  char buf[160];
  int m, p, s, k;
  tpll_reset_model ();
  tpll_draw_dividers (tc, &m, &p, &s, &k);
  PM.reg[R_GNRL] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffULL) & ~LOCK_STATUS;
  PM.can_lock = 1;
  PM.lock_after = (unsigned) hegel_draw_int (tc, 0, 50);
  u32 g0 = PM.reg[R_GNRL], div0 = PM.reg[R_DIV0], div1 = PM.reg[R_DIV1];
  int is1443 = hegel_draw_int (tc, 0, 1);
  snprintf (buf, sizeof buf, "%s GNRL_CTL 0x%08x, lock after %u polls", is1443 ? "1443x" : "1416x",
            g0, PM.lock_after);
  hegel_note (tc, buf);

  struct clk_hw * hw = tpll_register (is1443 ? &imx_1443x_pll : &imx_1416x_pll);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  HEGEL_ASSERT (PM.reg[R_GNRL] == (g0 & ~BYPASS_MASK), "registration: GNRL_CTL 0x%08x -> 0x%08x",
                g0, PM.reg[R_GNRL]);
  const struct clk_ops * ops = tpll_ops (hw);
  HEGEL_ASSERT (ops->prepare && ops->unprepare && ops->is_prepared, "ops");

  int prepared = !!(PM.reg[R_GNRL] & RST_MASK);
  hegel_collection c = hegel_collection_new (tc, 0, 20);
  while (hegel_collection_more (tc, c)) {
    int op = hegel_draw_int (tc, 0, 2);
    u32 before = PM.reg[R_GNRL];
    unsigned nlog0 = PM.nlog;
    if (op == 0) {
      hegel_note (tc, "prepare");
      int r = ops->prepare (hw);
      HEGEL_ASSERT (r == 0, "prepare returned %d", r);
      HEGEL_ASSERT ((PM.reg[R_GNRL] & RST_MASK) && !(PM.reg[R_GNRL] & BYPASS_MASK),
                    "after prepare GNRL_CTL 0x%08x", PM.reg[R_GNRL]);
      if (before & RST_MASK)
        HEGEL_ASSERT (PM.nlog == nlog0, "prepare of a running PLL wrote %u times",
                      PM.nlog - nlog0);
      prepared = 1;
    } else if (op == 1) {
      hegel_note (tc, "unprepare");
      ops->unprepare (hw);
      HEGEL_ASSERT (PM.reg[R_GNRL] == (before & ~RST_MASK), "unprepare: 0x%08x -> 0x%08x",
                    before, PM.reg[R_GNRL]);
      prepared = 0;
    } else {
      int ip = ops->is_prepared (hw);
      snprintf (buf, sizeof buf, "is_prepared -> %d", ip);
      hegel_note (tc, buf);
      HEGEL_ASSERT (ip == prepared, "is_prepared %d, model %d (GNRL_CTL 0x%08x)", ip, prepared,
                    PM.reg[R_GNRL]);
    }
    HEGEL_ASSERT (PM.reg[R_DIV0] == div0 && PM.reg[R_DIV1] == div1, "dividers changed");
    HEGEL_ASSERT (!PM.bad, "access outside the PLL block");
  }
  hegel_collection_free (tc, c);
  tpll_free (hw);
}

int main (void)
{
  hegel_run_test_n (test_pll14xx_prepare, 1000);
  return 0;
}
