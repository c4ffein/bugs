/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rational_best_approximation (lib/math/rational.c, the engine of the
** fractional divider) against a brute force.  For N/D and bounds max_n,
** max_d, the result n/d must satisfy 0 <= n <= max_n, 1 <= d <= max_d, and
** be at least as close to N/D as every fraction within the bounds (the
** brute force tries, for each d, the two numerators around N*d/D, clamped).
** Errors are compared exactly: |n*D - N*d| / d, cross-multiplied in 128 bits. */
#include "div_harness.h"

typedef unsigned __int128 u128;

/* |n/d - N/D| * D = |n*D - N*d| / d; compare e1/d1 against e2/d2. */
static u128 err_num (u64 n, u64 d, u64 N, u64 D)
{
  u128 a = (u128) n * D, b = (u128) N * d;
  return a > b ? a - b : b - a;
}

static void test_rational (hegel_testcase *tc)
{
  char buf[256];
  u64 N = hegel_draw_u64 (tc, 0, 1ull << 40);
  u64 D = hegel_draw_u64 (tc, 1, 1ull << 40);
  u64 max_n = hegel_draw_u64 (tc, 1, 1ull << hegel_draw_int (tc, 1, 16));
  u64 max_d = hegel_draw_u64 (tc, 1, 1ull << hegel_draw_int (tc, 1, 16));
  snprintf (buf, sizeof buf, "N=%llu D=%llu max_n=%llu max_d=%llu", (unsigned long long) N,
            (unsigned long long) D, (unsigned long long) max_n, (unsigned long long) max_d);
  hegel_note (tc, buf);

  unsigned long n = ~0ul, d = ~0ul;
  rational_best_approximation (N, D, max_n, max_d, &n, &d);
  snprintf (buf, sizeof buf, "kernel: %lu/%lu", n, d);
  hegel_note (tc, buf);
  HEGEL_ASSERT (n <= max_n, "numerator %lu > max %llu", n, (unsigned long long) max_n);
  HEGEL_ASSERT (d >= 1 && d <= max_d, "denominator %lu outside [1, %llu]", d,
                (unsigned long long) max_d);

  u64 bn = 0, bd = 1;
  u128 be = err_num (0, 1, N, D);
  for (u64 dd = 1; dd <= max_d; dd++) {
    u64 lo = (u64) (((u128) N * dd) / D);
    for (int k = 0; k < 2; k++) {
      u64 nn = lo + (u64) k;
      if (nn > max_n)
        nn = max_n;
      u128 e = err_num (nn, dd, N, D);
      if (e * bd < be * dd) {
        be = e;
        bn = nn;
        bd = dd;
      }
    }
  }
  u128 ke = err_num (n, d, N, D);
  HEGEL_ASSERT (ke * bd <= be * d, "kernel %lu/%lu is farther from %llu/%llu than %llu/%llu", n,
                d, (unsigned long long) N, (unsigned long long) D, (unsigned long long) bn,
                (unsigned long long) bd);
}

int main (void)
{
  hegel_run_test_n (test_rational, 1000);
  return 0;
}
