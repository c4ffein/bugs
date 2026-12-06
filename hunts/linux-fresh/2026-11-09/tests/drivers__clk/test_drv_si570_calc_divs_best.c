/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si570.c: differential test of si570_calc_divs() against a brute
** force over every legal (HS_DIV, N1) pair (HS_DIV in {4,5,6,7,9,11}, N1 =
** 1 or even <= 128).  For every f in [SI570_MIN_FREQ, SI570_MAX_FREQ]:
**   - calc_divs succeeds iff some legal pair puts FDCO in [FDCO_MIN, FDCO_MAX];
**   - the pair it returns is legal and puts FDCO in range;
**   - its FDCO is the smallest legal one (the code keeps "best_fdco", the
**     lowest, as AN334 recommends for power);
**   - rfreq == (fdco << 28) / fxtal and fits the 38-bit register field.
** The interesting inputs are exact edges f = FDCO_MIN / (hs * n1). */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si570.c"
#include "drv_si570_gen.h"

static void test_si570_calc_divs_best (hegel_testcase *tc)
{
  u64 fxtal = drv_si570_draw_fxtal (tc);
  unsigned long f = drv_si570_draw_freq (tc, SI570_MIN_FREQ, SI570_MAX_FREQ);
  struct clk_si570 data;
  struct i2c_client client;
  char buf[200];

  drv_si570_init (&data, &client, &clk_si570_info, fxtal);
  snprintf (buf, sizeof buf, "f=%lu fxtal=%llu", f, (unsigned long long)fxtal);
  hegel_note (tc, buf);

  unsigned int ohs = 0, on1 = 0;
  u64 best = drv_si570_best_fdco (f, &ohs, &on1);
  snprintf (buf, sizeof buf, "oracle: fdco=%llu hs=%u n1=%u", (unsigned long long)best, ohs, on1);
  hegel_note (tc, buf);

  u64 rfreq = 0;
  unsigned int n1 = 0, hs = 0;
  int err = si570_calc_divs (f, &data, &rfreq, &n1, &hs);

  if (best == 0) {
    HEGEL_ASSERT (err != 0, "calc_divs(%lu) succeeded (hs=%u n1=%u) but no legal pair exists",
                  f, hs, n1);
    return;
  }
  HEGEL_ASSERT (err == 0, "calc_divs(%lu) = %d but hs=%u n1=%u gives fdco=%llu in range",
                f, err, ohs, on1, (unsigned long long)best);

  int hs_ok = 0;
  for (size_t i = 0; i < ARRAY_SIZE (drv_si570_hs); i++)
    hs_ok |= hs == drv_si570_hs[i];
  HEGEL_ASSERT (hs_ok, "illegal hs_div %u (f=%lu)", hs, f);
  HEGEL_ASSERT (drv_si570_n1_legal (n1), "illegal n1 %u (f=%lu)", n1, f);

  u64 fdco = (u64)f * hs * n1;
  HEGEL_ASSERT (fdco >= (u64)FDCO_MIN && fdco <= (u64)FDCO_MAX,
                "fdco %llu out of range (f=%lu hs=%u n1=%u)", (unsigned long long)fdco, f, hs, n1);
  HEGEL_ASSERT (fdco == best, "calc_divs fdco %llu (hs=%u n1=%u), oracle %llu (hs=%u n1=%u)",
                (unsigned long long)fdco, hs, n1, (unsigned long long)best, ohs, on1);
  HEGEL_ASSERT (rfreq == (fdco << 28) / fxtal, "rfreq %llu != (fdco<<28)/fxtal",
                (unsigned long long)rfreq);
  HEGEL_ASSERT (rfreq < (1ULL << 38), "rfreq %llu does not fit 38 bits",
                (unsigned long long)rfreq);
}

int main (void)
{
  hegel_run_test_n (test_si570_calc_divs_best, 2000);
  return 0;
}
