/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si544.c: si544_calc_muldiv() for every valid frequency must pick
** dividers inside the fields' documented ranges (struct clk_si544_muldiv
** kernel-doc: hs_div 5..2046, even when > 33 or when ls_div_bits != 0,
** ls_div_bits 0..5; fb_div_int is 11 bits in the registers), put the VCO
** at or above FVCO_MIN, and the center rate computed back from those
** settings must be the requested frequency to within 1 Hz.
** Layers: (1) si544_calc_muldiv / si544_calc_center_rate from the kernel
** checkout, (2) this property, (3) the Makefile runner. */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si544.c"
#include "drv_si544_gen.h"

static void test_si544_muldiv_ranges (hegel_testcase *tc)
{
  int ci;
  const struct si544_clk_desc *chip = drv_si544_draw_chip (tc, &ci);
  unsigned long f = drv_si544_draw_freq (tc, chip);
  struct clk_si544_muldiv s;
  char buf[160];

  memset (&s, 0, sizeof s);
  s.xo_freq = chip->xo_freq;
  snprintf (buf, sizeof buf, "chip=%s f=%lu", drv_si544_chip_names[ci], f);
  hegel_note (tc, buf);

  int err = si544_calc_muldiv (&s, f);
  HEGEL_ASSERT (err == 0, "calc_muldiv(%lu) = %d", f, err);

  snprintf (buf, sizeof buf, "hs_div=%u ls_div_bits=%u fb_int=%u fb_frac=%u",
            s.hs_div, s.ls_div_bits, s.fb_div_int, s.fb_div_frac);
  hegel_note (tc, buf);

  HEGEL_ASSERT (s.ls_div_bits <= 5, "ls_div_bits %u > 5 (f=%lu)", s.ls_div_bits, f);
  HEGEL_ASSERT (s.hs_div >= 5 && s.hs_div <= HS_DIV_MAX,
                "hs_div %u outside 5..%d (f=%lu)", s.hs_div, HS_DIV_MAX, f);
  /* The register field is 11 bits: (reg[1] & 0x07) << 8 | reg[0]. */
  HEGEL_ASSERT (s.hs_div <= 0x7ff, "hs_div %u does not fit its 11-bit field (f=%lu)",
                s.hs_div, f);
  if (s.hs_div > HS_DIV_MAX_ODD || s.ls_div_bits)
    HEGEL_ASSERT ((s.hs_div & 1) == 0, "hs_div %u odd but must be even (ls=%u f=%lu)",
                  s.hs_div, s.ls_div_bits, f);
  HEGEL_ASSERT (s.fb_div_int <= 0x7ff, "fb_div_int %u > 11 bits (f=%lu)", s.fb_div_int, f);

  u64 vco = ((u64)f << s.ls_div_bits) * s.hs_div;
  HEGEL_ASSERT (vco >= FVCO_MIN, "vco %llu below FVCO_MIN (f=%lu)",
                (unsigned long long)vco, f);

  unsigned long back = si544_calc_center_rate (&s);
  long long diff = (long long)back - (long long)f;
  HEGEL_ASSERT (diff >= -1 && diff <= 1, "center rate %lu for requested %lu (diff %lld)",
                back, f, diff);
}

int main (void)
{
  hegel_run_test_n (test_si544_muldiv_ranges, 2000);
  return 0;
}
