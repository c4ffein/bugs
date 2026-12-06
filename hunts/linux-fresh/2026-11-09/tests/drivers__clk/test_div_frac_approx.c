/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk_fractional_divider_general_approximation, with and without
** CLK_FRAC_DIVIDER_POWER_OF_TWO_PS / _ZERO_BASED, any request (above the
** parent too: clk_fd_determine_rate forwards those when the clock has
** CLK_SET_RATE_PARENT).  Properties:
**   - m <= max_m, 1 <= n <= max_n (the field limits for the flags);
**   - the parent rate is not changed;
**   - for a request at or above the parent, PS has nothing to scale (the
**     prescaler can only divide), so parent * m / n is no farther from the
**     request than the parent itself (m = n = 1 is always available).
** Reading the code: with PS, scale = fls_long(parent / rate - 1); for
** rate > parent that is fls_long(ULONG_MAX) = 64, and rate is shifted left
** by 64 - nwidth, wrapping. */
#include "div_harness.h"

typedef unsigned __int128 u128;

static void test_frac_approx (hegel_testcase *tc)
{
  struct clk_fractional_divider fd;
  char buf[256];

  div_reset (tc);
  int mw = hegel_draw_int (tc, 1, 16), nw = hegel_draw_int (tc, 1, 16);
  bool zb = hegel_draw_bool (tc), ps = hegel_draw_bool (tc);
  unsigned long p = div_draw_parent (tc);
  bool above = hegel_draw_bool (tc);
  unsigned long rate = above ? (unsigned long) hegel_draw_u64 (tc, p, 4 * (u64) p)
                             : (unsigned long) hegel_draw_u64 (tc, 1, p);
  snprintf (buf, sizeof buf, "mwidth=%d nwidth=%d zero_based=%d ps=%d parent=%lu rate=%lu", mw,
            nw, zb, ps, p, rate);
  hegel_note (tc, buf);

  memset (&fd, 0, sizeof fd);
  fd.mwidth = (u8) mw;
  fd.nwidth = (u8) nw;
  fd.nshift = (u8) mw;
  fd.flags = (u8) ((zb ? CLK_FRAC_DIVIDER_ZERO_BASED : 0) | (ps ? CLK_FRAC_DIVIDER_POWER_OF_TWO_PS : 0));

  unsigned long max_m = zb ? (1ul << mw) : (1ul << mw) - 1;
  unsigned long max_n = zb ? (1ul << nw) : (1ul << nw) - 1;
  unsigned long pr = p, m = ~0ul, n = ~0ul;
  clk_fractional_divider_general_approximation (&fd.hw, rate, &pr, &m, &n);
  snprintf (buf, sizeof buf, "m=%lu n=%lu", m, n);
  hegel_note (tc, buf);
  HEGEL_ASSERT (pr == p, "parent rate changed %lu -> %lu", p, pr);
  HEGEL_ASSERT (m <= max_m, "m=%lu > max %lu", m, max_m);
  HEGEL_ASSERT (n >= 1 && n <= max_n, "n=%lu outside [1, %lu]", n, max_n);

  if (rate >= p) {
    /* |p*m/n - rate| <= |p - rate|, i.e. |p*m - rate*n| <= n * (rate - p) */
    u128 a = (u128) p * m, b = (u128) rate * n;
    u128 e = a > b ? a - b : b - a;
    HEGEL_ASSERT (e <= (u128) n * (rate - p),
                  "request %lu >= parent %lu: %lu*%lu/%lu = %llu is farther than the parent", rate,
                  p, p, m, n, (unsigned long long) ((u64) p * m / n));
  }
}

int main (void)
{
  hegel_run_test_n (test_frac_approx, 2000);
  return 0;
}
