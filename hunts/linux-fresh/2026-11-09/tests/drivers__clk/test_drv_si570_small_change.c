/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si570.c: the "small change" path.  From a programmed frequency f0,
** si570_set_rate(f1) with |f1 - f0| < 3500 ppm of f0 only rescales RFREQ:
**   rfreq' = (rfreq * f1 + f0 / 2) / f0          (si570_set_frequency_small)
** after which si570_recalc_rate must report f1 to within 2 Hz.  rfreq is
** ~ fdco / fxtal * 2^28 (about 2^33.6 at the top of the FDCO range) and f1
** reaches 1.4175e9 (~2^30.4), so the u64 product rfreq * f1 is worth
** checking near the top of the Si570 range. */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si570.c"
#include "drv_si570_gen.h"

static void test_si570_small_change (hegel_testcase *tc)
{
  u64 fxtal = drv_si570_draw_fxtal (tc);
  unsigned long f0 = drv_si570_draw_freq (tc, SI570_MIN_FREQ, SI570_MAX_FREQ);
  hegel_assume (tc, drv_si570_divisible (f0));
  long span = (long)((u64)f0 * 34 / 10000);
  long d = (long)hegel_draw_i64 (tc, -span, span);
  unsigned long f1 = (unsigned long)((long)f0 + d);
  hegel_assume (tc, f1 >= SI570_MIN_FREQ && f1 <= SI570_MAX_FREQ && f1 != f0);

  struct clk_si570 data;
  struct i2c_client client;
  char buf[220];

  drv_si570_init (&data, &client, &clk_si570_info, fxtal);
  HEGEL_ASSERT (si570_set_frequency (&data, f0) == 0, "set_frequency(%lu) failed", f0);
  data.frequency = f0;
  snprintf (buf, sizeof buf, "f0=%lu f1=%lu fxtal=%llu hs=%u n1=%u rfreq=%llu", f0, f1,
            (unsigned long long)fxtal, data.hs_div, data.n1, (unsigned long long)data.rfreq);
  hegel_note (tc, buf);

  unsigned int nw = drv_fake_regmap.nwrites;
  int err = si570_set_rate (&data.hw, f1, 0);
  HEGEL_ASSERT (err == 0, "set_rate(%lu) from %lu = %d", f1, f0, err);
  HEGEL_ASSERT (drv_fake_regmap.nwrites > nw, "set_rate wrote nothing");
  HEGEL_ASSERT (data.frequency == f1, "frequency field %llu, wanted %lu",
                (unsigned long long)data.frequency, f1);

  unsigned long back = si570_recalc_rate (&data.hw, 0);
  long long diff = (long long)back - (long long)f1;
  hegel_target (tc, (double)f0, "f0");
  HEGEL_ASSERT (diff >= -2 && diff <= 2,
                "small change %lu -> %lu: recalc says %lu (diff %lld), rfreq now %llu",
                f0, f1, back, diff, (unsigned long long)data.rfreq);
}

int main (void)
{
  hegel_run_test_n (test_si570_small_change, 1500);
  return 0;
}
