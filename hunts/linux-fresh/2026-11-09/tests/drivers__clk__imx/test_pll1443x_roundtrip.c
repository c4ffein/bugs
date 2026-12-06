/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* PLL1443x (drivers/clk/imx/clk-pll14xx.c): determine_rate, set_rate and
** recalc_rate together, the way the clk core uses them.
**
** From drawn current dividers (valid), a drawn reference rate and a drawn
** target rate the dividers can reach (64 * prate / 4032 .. min(1023 * prate,
** 2 GHz)), properties:
**  - determine_rate returns 0 and a rate r1 the PLL can make: some valid
**    (m, p, s, k) gives exactly r1 (checked on what set_rate programs);
**  - accuracy: |r1 - target| <= prate / 65536 + 1 (the k step of the
**    coarsest setting, p = 1, s = 0; every target in range has a setting
**    within half a step of it);
**  - set_rate(r1) returns 0 (the PLL locks), programs dividers inside the
**    constraints (1 <= p <= 63, 64 <= m <= 1023, s <= 6) and leaves the PLL
**    out of reset and bypass;
**  - round trip: recalc_rate after set_rate(r1) gives r1 back;
**  - determine_rate(r1) == r1 (a rate the PLL just reported is kept). */
#include "tpll_common.h"

static void test_pll1443x_roundtrip (hegel_testcase * tc)
{
  char buf[200];
  int m, p, s, k;
  tpll_reset_model ();
  tpll_draw_dividers (tc, &m, &p, &s, &k);
  PM.reg[R_GNRL] = RST_MASK | CLKE_MASK;
  PM.can_lock = 1;
  PM.lock_after = (unsigned) hegel_draw_int (tc, 0, 20);
  unsigned long prate = tpll_draw_prate (tc);
  /* reachable outputs: m >= 64 with p <= 63, s <= 6 down to 64 * prate / 4032,
  ** up to 1023 * prate; keep under 2 GHz */
  uint64_t lo = 64ull * prate / 4032 + 1, hi = 1023ull * prate;
  if (hi > 2000000000ull)
    hi = 2000000000ull;
  unsigned long target = (unsigned long) hegel_draw_u64 (tc, lo, hi);
  snprintf (buf, sizeof buf, "current m %d p %d s %d k %d, prate %lu, target %lu", m, p, s, k,
            prate, target);
  hegel_note (tc, buf);

  struct clk_hw * hw = tpll_register (&imx_1443x_pll);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = tpll_ops (hw);

  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = target;
  req.best_parent_rate = prate;
  int r = ops->determine_rate (hw, &req);
  unsigned long r1 = req.rate;
  snprintf (buf, sizeof buf, "determine_rate -> %lu", r1);
  hegel_note (tc, buf);
  HEGEL_ASSERT (r == 0, "determine_rate returned %d", r);
  unsigned long err = r1 > target ? r1 - target : target - r1;
  HEGEL_ASSERT (err <= prate / 65536 + 1, "target %lu -> %lu: off by %lu Hz (> %lu)", target,
                r1, err, prate / 65536 + 1);

  r = ops->set_rate (hw, r1, prate);
  HEGEL_ASSERT (r == 0, "set_rate(%lu) returned %d", r1, r);
  HEGEL_ASSERT (!PM.bad, "access outside the PLL block");
  u32 d0 = PM.reg[R_DIV0], d1 = PM.reg[R_DIV1];
  int nm = (int) FIELD_GET (MDIV_MASK, d0), np = (int) FIELD_GET (PDIV_MASK, d0);
  int ns = (int) FIELD_GET (SDIV_MASK, d0), nk = (int) (s16) FIELD_GET (KDIV_MASK, d1);
  snprintf (buf, sizeof buf, "programmed m %d p %d s %d k %d", nm, np, ns, nk);
  hegel_note (tc, buf);
  HEGEL_ASSERT (np >= 1 && np <= 63 && nm >= 64 && nm <= 1023 && ns <= 6,
                "programmed dividers out of range: m %d p %d s %d", nm, np, ns);
  HEGEL_ASSERT ((PM.reg[R_GNRL] & RST_MASK) && !(PM.reg[R_GNRL] & BYPASS_MASK),
                "after set_rate GNRL_CTL = 0x%08x (reset or bypass left on)", PM.reg[R_GNRL]);
  uint64_t f = tpll_fout (nm, np, ns, nk, prate);
  unsigned long r2 = ops->recalc_rate (hw, prate);
  HEGEL_ASSERT (r2 == f, "recalc_rate %lu, the dividers give %llu", r2, (unsigned long long) f);
  HEGEL_ASSERT (r2 == r1, "determine_rate said %lu, after set_rate the PLL runs at %lu", r1, r2);

  memset (&req, 0, sizeof req);
  req.rate = r1;
  req.best_parent_rate = prate;
  ops->determine_rate (hw, &req);
  HEGEL_ASSERT (req.rate == r1, "determine_rate(%lu) -> %lu: not idempotent", r1, req.rate);
  tpll_free (hw);
}

int main (void)
{
  hegel_run_test_n (test_pll1443x_roundtrip, 1000);
  return 0;
}
