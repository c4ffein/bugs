/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si544.c: the driver's own comment says "VCO range is 10.8 .. 12.1
** GHz, max depends on speed grade".  si544_calc_muldiv picks the minimal
** HS_DIV (rounded up, then up again to an even value), so the VCO is
** ls_freq * hs_div; check it never exceeds 12.1 GHz for any frequency the
** chip accepts (is_valid_frequency: SI544_MIN_FREQ..max_freq).
** Low confidence on the bound itself: the comment is the only source used
** here (the datasheet may allow a little more for the A grade). */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si544.c"
#include "drv_si544_gen.h"

#define DRV_SI544_FVCO_MAX 12100000000ULL

static void test_si544_vco_max (hegel_testcase *tc)
{
  int ci;
  const struct si544_clk_desc *chip = drv_si544_draw_chip (tc, &ci);
  unsigned long f = drv_si544_draw_freq (tc, chip);
  struct clk_si544_muldiv s;
  char buf[120];

  memset (&s, 0, sizeof s);
  s.xo_freq = chip->xo_freq;
  snprintf (buf, sizeof buf, "chip=%s f=%lu", drv_si544_chip_names[ci], f);
  hegel_note (tc, buf);
  HEGEL_ASSERT (si544_calc_muldiv (&s, f) == 0, "calc_muldiv failed");

  u64 vco = ((u64)f << s.ls_div_bits) * s.hs_div;
  hegel_target (tc, (double)vco / 1e6, "vco_mhz");
  HEGEL_ASSERT (vco <= DRV_SI544_FVCO_MAX,
                "f=%lu: hs_div=%u ls_div_bits=%u puts the VCO at %llu Hz > 12.1 GHz",
                f, s.hs_div, s.ls_div_bits, (unsigned long long)vco);
}

int main (void)
{
  hegel_run_test_n (test_si544_vco_max, 2000);
  return 0;
}
