/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si514.c: si514_calc_muldiv() for every frequency in
** [SI514_MIN_FREQ, SI514_MAX_FREQ] must succeed and pick settings inside
** the ranges struct clk_si514_muldiv documents ("hs_div must be even and
** 10<=x<=1022", "m_int 65..78", m_frac 29 bits, ls_div_bits 0..5 for
** LS_DIV 1..32) with FVCO_MIN <= VCO <= FVCO_MAX, and si514_calc_rate() of
** those settings must give the frequency back to within 1 Hz. */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si514.c"
#include "drv_si514_gen.h"

static void test_si514_muldiv (hegel_testcase *tc)
{
  unsigned long f = drv_si514_draw_freq (tc);
  struct clk_si514_muldiv s;
  char buf[160];

  memset (&s, 0, sizeof s);
  snprintf (buf, sizeof buf, "f=%lu", f);
  hegel_note (tc, buf);

  int err = si514_calc_muldiv (&s, f);
  HEGEL_ASSERT (err == 0, "calc_muldiv(%lu) = %d", f, err);
  snprintf (buf, sizeof buf, "hs_div=%u ls_div_bits=%u m_int=%u m_frac=%u",
            s.hs_div, s.ls_div_bits, s.m_int, s.m_frac);
  hegel_note (tc, buf);

  HEGEL_ASSERT (s.ls_div_bits <= 5, "ls_div_bits %u > 5 (f=%lu)", s.ls_div_bits, f);
  HEGEL_ASSERT ((s.hs_div & 1) == 0, "hs_div %u odd (f=%lu)", s.hs_div, f);
  HEGEL_ASSERT (s.hs_div >= 10 && s.hs_div <= HS_DIV_MAX,
                "hs_div %u outside 10..%d (f=%lu)", s.hs_div, HS_DIV_MAX, f);
  HEGEL_ASSERT (s.m_int >= 65 && s.m_int <= 78, "m_int %u outside 65..78 (f=%lu)", s.m_int, f);
  HEGEL_ASSERT (s.m_frac < BIT (29), "m_frac %u > 29 bits", s.m_frac);

  u64 vco = ((u64)f << s.ls_div_bits) * s.hs_div;
  HEGEL_ASSERT (vco >= FVCO_MIN && vco <= FVCO_MAX, "vco %llu outside [%u, %u] (f=%lu)",
                (unsigned long long)vco, FVCO_MIN, FVCO_MAX, f);

  unsigned long back = si514_calc_rate (&s);
  long long diff = (long long)back - (long long)f;
  HEGEL_ASSERT (diff >= -1 && diff <= 1, "calc_rate %lu for requested %lu", back, f);
}

int main (void)
{
  hegel_run_test_n (test_si514_muldiv, 2000);
  return 0;
}
