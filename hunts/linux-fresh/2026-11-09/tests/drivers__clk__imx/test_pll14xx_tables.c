/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The PLL14xx rate tables (drivers/clk/imx/clk-pll14xx.c) and the 1416x
** table lookup.
**
** Properties:
**  - (table contract) every entry of imx_pll1416x_tbl and imx_pll1443x_tbl
**    meets the divider constraints the driver states (1 <= p <= 63,
**    64 <= m <= 1023, 0 <= s <= 6, -32768 <= k <= 32767; k = 0 for the
**    integer 1416x) and its rate is what the PLL produces from the 24 MHz
**    reference: (m * 65536 + k) * 24e6 / (p * 65536 * 2^s), exactly;
**  - (clk.h NOTE, relied on by clk_pll1416x_determine_rate) each table is in
**    strictly descending order;
**  - (determine) for any requested rate, the 1416x determine_rate returns
**    the largest table rate <= the request, or the smallest table rate when
**    the request is below all of them, and returns 0;
**  - (set) set_rate of a rate not in the table is -EINVAL with no register
**    write; of a table rate, it programs that entry and recalc_rate then
**    gives the rate back. */
#include "tpll_common.h"

static void check_table (const struct imx_pll14xx_rate_table * t, int n, int integer,
                         const char * name)
{
  int i;
  for (i = 0; i < n; i++) {
    int k = (int) (s16) (u16) t[i].kdiv;
    HEGEL_ASSERT (t[i].pdiv >= 1 && t[i].pdiv <= 63 && t[i].mdiv >= 64 && t[i].mdiv <= 1023
                  && t[i].sdiv <= 6, "%s[%d]: m %u p %u s %u out of range", name, i,
                  t[i].mdiv, t[i].pdiv, t[i].sdiv);
    HEGEL_ASSERT (!integer || t[i].kdiv == 0, "%s[%d]: k %u on an integer PLL", name, i,
                  t[i].kdiv);
    uint64_t f = tpll_fout ((int) t[i].mdiv, (int) t[i].pdiv, (int) t[i].sdiv, k, 24000000);
    HEGEL_ASSERT (f == t[i].rate, "%s[%d]: rate %u but m %u p %u s %u k %d give %llu", name, i,
                  t[i].rate, t[i].mdiv, t[i].pdiv, t[i].sdiv, k, (unsigned long long) f);
    if (i > 0)
      HEGEL_ASSERT (t[i].rate < t[i - 1].rate, "%s: entry %d (%u) not below entry %d (%u)",
                    name, i, t[i].rate, i - 1, t[i - 1].rate);
  }
}

static void test_pll14xx_tables (hegel_testcase * tc)
{
  char buf[160];
  int i, m, p, s, k;
  check_table (imx_pll1416x_tbl, (int) ARRAY_SIZE (imx_pll1416x_tbl), 1, "imx_pll1416x_tbl");
  check_table (imx_pll1443x_tbl, (int) ARRAY_SIZE (imx_pll1443x_tbl), 0, "imx_pll1443x_tbl");

  tpll_reset_model ();
  tpll_draw_dividers (tc, &m, &p, &s, &k);
  PM.reg[R_GNRL] = RST_MASK;
  PM.can_lock = 1;
  struct clk_hw * hw = tpll_register (&imx_1416x_pll);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = tpll_ops (hw);
  HEGEL_ASSERT (ops && ops->determine_rate && ops->set_rate && ops->recalc_rate, "ops");

  const struct imx_pll14xx_rate_table * t = imx_pll1416x_tbl;
  int n = (int) ARRAY_SIZE (imx_pll1416x_tbl);
  unsigned long want_rate = (unsigned long) hegel_draw_u64 (tc, 0, 2500000000ULL);
  if (hegel_draw_int (tc, 0, 1))
    want_rate = t[hegel_draw_int (tc, 0, n - 1)].rate + (unsigned long) hegel_draw_int (tc, -1, 1);
  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = want_rate;
  req.best_parent_rate = 24000000;
  snprintf (buf, sizeof buf, "1416x determine_rate(%lu)", want_rate);
  hegel_note (tc, buf);
  int r = ops->determine_rate (hw, &req);
  unsigned long expect = t[n - 1].rate;
  for (i = 0; i < n; i++)
    if (t[i].rate <= want_rate) { expect = t[i].rate; break; }
  HEGEL_ASSERT (r == 0 && req.rate == expect, "determine_rate(%lu) -> %lu (ret %d), expected %lu",
                want_rate, req.rate, r, expect);

  /* set_rate */
  int in_table = 0;
  for (i = 0; i < n; i++)
    if (t[i].rate == want_rate) in_table = 1;
  unsigned nlog0 = PM.nlog;
  r = ops->set_rate (hw, want_rate, 24000000);
  if (!in_table) {
    HEGEL_ASSERT (r == -EINVAL && PM.nlog == nlog0, "set_rate(%lu) not in table: ret %d, %u "
                  "writes", want_rate, r, PM.nlog - nlog0);
  } else {
    HEGEL_ASSERT (r == 0, "set_rate(%lu) -> %d", want_rate, r);
    unsigned long got = ops->recalc_rate (hw, 24000000);
    HEGEL_ASSERT (got == want_rate, "set_rate(%lu) then recalc_rate -> %lu", want_rate, got);
  }
  HEGEL_ASSERT (!PM.bad, "access outside the PLL block");
  tpll_free (hw);
}

int main (void)
{
  hegel_run_test_n (test_pll14xx_tables, 500);
  return 0;
}
