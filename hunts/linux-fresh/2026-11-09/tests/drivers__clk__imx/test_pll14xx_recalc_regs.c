/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* PLL14xx recalc_rate / determine_rate (drivers/clk/imx/clk-pll14xx.c) on
** whatever the divider registers hold (a bootloader, firmware or another
** OS may have left any value there; the clk core calls recalc_rate on
** registration and determine_rate on the first set).
**
** Properties, for arbitrary 32-bit DIV_CTL0 / DIV_CTL1 and either type:
**  - recalc_rate does not crash and, when PDIV is non-zero, equals the
**    formula (m * 65536 + k) * prate / (p * 65536 * 2^s) on the fields
**    (k only for the 1443x, signed 16 bits), truncated to unsigned long;
**  - 1443x determine_rate for any target does not crash (it reads the same
**    registers to try a k-only change first).
** Suspected red: PDIV = 0 divides by zero in pll14xx_calc_rate (no check),
** in both paths. */
#include "tpll_common.h"

static void test_pll14xx_recalc_regs (hegel_testcase * tc)
{
  char buf[200];
  tpll_reset_model ();
  int is1443 = hegel_draw_int (tc, 0, 1);
  PM.reg[R_DIV0] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffULL);
  PM.reg[R_DIV1] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffULL);
  PM.reg[R_GNRL] = RST_MASK;
  PM.can_lock = 1;
  unsigned long prate = tpll_draw_prate (tc);
  unsigned long target = (unsigned long) hegel_draw_u64 (tc, 1, 4000000000ULL);
  u32 d0 = PM.reg[R_DIV0], d1 = PM.reg[R_DIV1];
  int m = (int) FIELD_GET (MDIV_MASK, d0), p = (int) FIELD_GET (PDIV_MASK, d0);
  int s = (int) FIELD_GET (SDIV_MASK, d0), k = is1443 ? (int) (s16) FIELD_GET (KDIV_MASK, d1) : 0;
  snprintf (buf, sizeof buf, "%s DIV_CTL0 0x%08x (m %d p %d s %d) DIV_CTL1 0x%08x (k %d) "
            "prate %lu", is1443 ? "1443x" : "1416x", d0, m, p, s, d1, k, prate);
  hegel_note (tc, buf);

  struct clk_hw * hw = tpll_register (is1443 ? &imx_1443x_pll : &imx_1416x_pll);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = tpll_ops (hw);

  unsigned long got = ops->recalc_rate (hw, prate);
  if (p != 0) {
    /* the driver: u64 fout = prate * (m * 65536 + k) [in int, then u64], / (p * 65536 << s) */
    uint64_t f = (uint64_t) prate * (uint64_t) (int64_t) (m * 65536 + k);
    f /= (uint32_t) ((p * 65536) << s);
    HEGEL_ASSERT (got == (unsigned long) (long) (int64_t) f, "recalc_rate %lu, formula %llu",
                  got, (unsigned long long) f);
  }
  if (is1443) {
    struct clk_rate_request req;
    memset (&req, 0, sizeof req);
    req.rate = target;
    req.best_parent_rate = prate;
    snprintf (buf, sizeof buf, "determine_rate(%lu)", target);
    hegel_note (tc, buf);
    int r = ops->determine_rate (hw, &req);
    HEGEL_ASSERT (r == 0, "determine_rate returned %d", r);
  }
  tpll_free (hw);
}

int main (void)
{
  hegel_run_test_n (test_pll14xx_recalc_regs, 1000);
  return 0;
}
