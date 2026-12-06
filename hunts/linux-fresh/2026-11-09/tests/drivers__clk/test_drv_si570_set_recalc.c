/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si570.c: si570_set_frequency(f) (the "big change" path of set_rate)
** writes HS_DIV / N1 / RFREQ into the (fake) register file; si570_get_divs
** must read back exactly the hs_div, n1 and rfreq the driver keeps in
** struct clk_si570, and si570_recalc_rate must report f to within 2 Hz
** (the fixed-point error is below fxtal / 2^28 ~ 0.43 Hz plus one floor). */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si570.c"
#include "drv_si570_gen.h"

static void test_si570_set_recalc (hegel_testcase *tc)
{
  u64 fxtal = drv_si570_draw_fxtal (tc);
  unsigned long f = drv_si570_draw_freq (tc, SI570_MIN_FREQ, SI570_MAX_FREQ);
  struct clk_si570 data;
  struct i2c_client client;
  char buf[200];

  drv_si570_init (&data, &client, &clk_si570_info, fxtal);
  snprintf (buf, sizeof buf, "f=%lu fxtal=%llu", f, (unsigned long long)fxtal);
  hegel_note (tc, buf);
  /* Edge frequencies the driver cannot divide at all are the business of
  ** test_drv_si570_calc_divs_best; here we need a configuration. */
  hegel_assume (tc, drv_si570_divisible (f));

  int err = si570_set_frequency (&data, f);
  HEGEL_ASSERT (err == 0, "set_frequency(%lu) = %d", f, err);
  data.frequency = f;
  snprintf (buf, sizeof buf, "hs=%u n1=%u rfreq=%llu", data.hs_div, data.n1,
            (unsigned long long)data.rfreq);
  hegel_note (tc, buf);

  u64 rfreq;
  unsigned int n1, hs;
  HEGEL_ASSERT (si570_get_divs (&data, &rfreq, &n1, &hs) == 0, "get_divs failed");
  HEGEL_ASSERT (hs == data.hs_div, "hs_div %u read back as %u (f=%lu)", data.hs_div, hs, f);
  HEGEL_ASSERT (n1 == data.n1, "n1 %u read back as %u (f=%lu)", data.n1, n1, f);
  HEGEL_ASSERT (rfreq == data.rfreq, "rfreq %llu read back as %llu (f=%lu)",
                (unsigned long long)data.rfreq, (unsigned long long)rfreq, f);

  unsigned long back = si570_recalc_rate (&data.hw, 0);
  long long diff = (long long)back - (long long)f;
  HEGEL_ASSERT (diff >= -2 && diff <= 2, "set_frequency(%lu) then recalc says %lu (diff %lld)",
                f, back, diff);
}

int main (void)
{
  hegel_run_test_n (test_si570_set_recalc, 1500);
  return 0;
}
