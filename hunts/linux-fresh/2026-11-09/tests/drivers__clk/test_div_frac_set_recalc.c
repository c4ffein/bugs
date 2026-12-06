/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk_fractional_divider_ops .set_rate / .recalc_rate on a fake register,
** random m/n field layout (widths 1..16, any non-overlapping positions),
** CLK_FRAC_DIVIDER_ZERO_BASED and _BIG_ENDIAN at random.  Properties:
**   - set_rate changes no bit outside the m and n fields;
**   - the fields hold m and n of rational_best_approximation(rate, parent)
**     (minus one under ZERO_BASED);
**   - recalc_rate afterwards is parent * m / n.
** Reading the code: under ZERO_BASED, max_m = BIT(mwidth), and for a rate
** far below parent / max_n the approximation is 0/1; set_rate then does
** m-- on 0 (ULONG_MAX) and ORs ULONG_MAX << mshift into the register. */
#include "div_harness.h"

static u32 reg;

static void test_frac_set_recalc (hegel_testcase *tc)
{
  struct clk_fractional_divider fd;
  char buf[256];

  div_reset (tc);
  int mw = hegel_draw_int (tc, 1, 16), nw = hegel_draw_int (tc, 1, 16);
  bool m_low = hegel_draw_bool (tc);
  int lw = m_low ? mw : nw;
  int slack = 32 - mw - nw;
  int lo_shift = hegel_draw_int (tc, 0, slack);
  int hi_shift = lo_shift + lw + hegel_draw_int (tc, 0, slack - lo_shift);
  int mshift = m_low ? lo_shift : hi_shift, nshift = m_low ? hi_shift : lo_shift;
  bool zb = hegel_draw_bool (tc), be = hegel_draw_bool (tc);
  u32 init = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFull);
  unsigned long p = div_draw_parent (tc);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 1, p);
  snprintf (buf, sizeof buf,
            "m: shift %d width %d, n: shift %d width %d, zero_based=%d be=%d reg=0x%08x "
            "parent=%lu rate=%lu", mshift, mw, nshift, nw, zb, be, init, p, rate);
  hegel_note (tc, buf);

  memset (&fd, 0, sizeof fd);
  fd.reg = &reg;
  fd.mshift = (u8) mshift;
  fd.mwidth = (u8) mw;
  fd.nshift = (u8) nshift;
  fd.nwidth = (u8) nw;
  fd.flags = (u8) ((zb ? CLK_FRAC_DIVIDER_ZERO_BASED : 0) | (be ? CLK_FRAC_DIVIDER_BIG_ENDIAN : 0));
  reg = be ? __builtin_bswap32 (init) : init;

  unsigned long max_m = zb ? (1ul << mw) : (1ul << mw) - 1;
  unsigned long max_n = zb ? (1ul << nw) : (1ul << nw) - 1;
  unsigned long m, n;
  rational_best_approximation (rate, p, max_m, max_n, &m, &n);
  snprintf (buf, sizeof buf, "approximation m=%lu n=%lu", m, n);
  hegel_note (tc, buf);

  int ret = clk_fractional_divider_ops.set_rate (&fd.hw, rate, p);
  HEGEL_ASSERT (ret == 0, "set_rate returned %d", ret);

  u32 after = be ? __builtin_bswap32 (reg) : reg;
  u32 mmask = (u32) (((1ul << mw) - 1) << mshift), nmask = (u32) (((1ul << nw) - 1) << nshift);
  u32 outside = ~(mmask | nmask);
  HEGEL_ASSERT ((after & outside) == (init & outside),
                "set_rate changed bits outside m/n: 0x%08x -> 0x%08x (fields 0x%08x)", init, after,
                mmask | nmask);
  unsigned long fm = (after & mmask) >> mshift, fn = (after & nmask) >> nshift;
  unsigned long em = zb ? m - 1 : m, en = zb ? n - 1 : n;
  HEGEL_ASSERT (fm == em && fn == en, "fields m=%lu n=%lu, expected %lu %lu (approx %lu/%lu)", fm,
                fn, em, en, m, n);

  unsigned long r = clk_fractional_divider_ops.recalc_rate (&fd.hw, p);
  unsigned long expect = (m && n) ? (unsigned long) (((u64) p * m) / n) : p;
  HEGEL_ASSERT (r == expect, "recalc %lu, expected parent*m/n = %lu", r, expect);
}

int main (void)
{
  hegel_run_test_n (test_frac_set_recalc, 2000);
  return 0;
}
