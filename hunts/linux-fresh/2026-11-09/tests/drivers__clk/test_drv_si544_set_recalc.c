/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si544.c: round trip through the (fake) register file.
**   1. program a valid start frequency f0: si544_calc_muldiv + si544_set_muldiv,
**      then si544_get_muldiv must read back exactly the fields written;
**   2. si544_set_rate(f1) (either the delta-M "small change" path or a full
**      reprogram) must succeed for any valid f1, and si544_recalc_rate must
**      then report f1 to within 2 Hz (the driver says "The accuracy is less
**      than 1 Hz, so any rate is possible" in determine_rate).
** A divider that does not fit its register field decodes as something
** else; an hs_div that decodes to 0 makes recalc divide by zero (SIGFPE,
** caught by fork mode). */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si544.c"
#include "drv_si544_gen.h"

static void test_si544_set_recalc (hegel_testcase *tc)
{
  int ci;
  const struct si544_clk_desc *chip = drv_si544_draw_chip (tc, &ci);
  unsigned long f0 = drv_si544_draw_freq (tc, chip);
  unsigned long f1;
  bool small = hegel_draw_bool (tc);
  char buf[200];

  if (small) {
    /* within the +-950 ppm delta-M window around f0 */
    long md = (long)si544_max_delta (f0);
    long d = (long)hegel_draw_i64 (tc, -md, md);
    f1 = (unsigned long)((long)f0 + d);
    hegel_assume (tc, f1 >= SI544_MIN_FREQ && f1 <= chip->max_freq);
  } else {
    f1 = drv_si544_draw_freq (tc, chip);
  }
  snprintf (buf, sizeof buf, "chip=%s f0=%lu f1=%lu small=%d",
            drv_si544_chip_names[ci], f0, f1, (int)small);
  hegel_note (tc, buf);

  struct clk_si544 data;
  memset (&data, 0, sizeof data);
  memset (&drv_fake_regmap, 0, sizeof drv_fake_regmap);
  data.regmap = &drv_fake_regmap;
  data.chip_info = chip;

  /* 1. program f0 and read it back */
  struct clk_si544_muldiv w, r;
  memset (&w, 0, sizeof w);
  w.xo_freq = chip->xo_freq;
  HEGEL_ASSERT (si544_calc_muldiv (&w, f0) == 0, "calc_muldiv(%lu) failed", f0);
  HEGEL_ASSERT (si544_set_delta_m (&data, 0) == 0, "set_delta_m failed");
  HEGEL_ASSERT (si544_set_muldiv (&data, &w) == 0, "set_muldiv failed");
  HEGEL_ASSERT (si544_get_muldiv (&data, &r) == 0, "get_muldiv failed");
  snprintf (buf, sizeof buf, "wrote hs=%u ls=%u int=%u frac=%u; read hs=%u ls=%u int=%u frac=%u",
            w.hs_div, w.ls_div_bits, w.fb_div_int, w.fb_div_frac,
            r.hs_div, r.ls_div_bits, r.fb_div_int, r.fb_div_frac);
  hegel_note (tc, buf);
  HEGEL_ASSERT (r.hs_div == w.hs_div && r.ls_div_bits == w.ls_div_bits,
                "dividers do not survive the registers (f0=%lu): hs %u->%u ls %u->%u",
                f0, w.hs_div, r.hs_div, w.ls_div_bits, r.ls_div_bits);
  HEGEL_ASSERT (r.fb_div_int == w.fb_div_int && r.fb_div_frac == w.fb_div_frac
                && r.delta_m == 0,
                "feedback divider does not survive the registers (f0=%lu)", f0);

  unsigned long now = si544_recalc_rate (&data.hw, 0);
  long long d0 = (long long)now - (long long)f0;
  HEGEL_ASSERT (d0 >= -2 && d0 <= 2, "after programming %lu, recalc says %lu", f0, now);

  /* 2. set_rate(f1) */
  int err = si544_set_rate (&data.hw, f1, 0);
  HEGEL_ASSERT (err == 0, "set_rate(%lu) from %lu returned %d", f1, f0, err);
  unsigned long got = si544_recalc_rate (&data.hw, 0);
  long long d1 = (long long)got - (long long)f1;
  HEGEL_ASSERT (d1 >= -2 && d1 <= 2, "set_rate(%lu) from %lu: recalc says %lu (diff %lld)",
                f1, f0, got, d1);
}

int main (void)
{
  hegel_run_test_n (test_si544_set_recalc, 1500);
  return 0;
}
