/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si514.c: si514_set_rate(f) writes the settings into the (fake)
** register file through si514_set_muldiv; si514_get_muldiv must read back
** exactly what si514_calc_muldiv chose, and si514_recalc_rate must report
** f to within 1 Hz.  An hs_div that does not fit the 10-bit field
** ((reg[6] & 0x03) << 8 | reg[5]) decodes to a different divider, and one
** that decodes to 0 makes recalc divide by zero (SIGFPE, caught by fork
** mode).  Also checks the output-enable bit is restored as it was. */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si514.c"
#include "drv_si514_gen.h"

static void test_si514_set_recalc (hegel_testcase *tc)
{
  unsigned long f = drv_si514_draw_freq (tc);
  bool oe = hegel_draw_bool (tc);
  struct clk_si514 data;
  struct clk_si514_muldiv want, got;
  char buf[200];

  memset (&data, 0, sizeof data);
  memset (&drv_fake_regmap, 0, sizeof drv_fake_regmap);
  data.regmap = &drv_fake_regmap;
  if (oe)
    drv_fake_regmap.regs[SI514_REG_CONTROL] = SI514_CONTROL_OE;

  memset (&want, 0, sizeof want);
  HEGEL_ASSERT (si514_calc_muldiv (&want, f) == 0, "calc_muldiv(%lu) failed", f);
  snprintf (buf, sizeof buf, "f=%lu oe=%d want hs=%u ls=%u m_int=%u m_frac=%u",
            f, (int)oe, want.hs_div, want.ls_div_bits, want.m_int, want.m_frac);
  hegel_note (tc, buf);

  int err = si514_set_rate (&data.hw, f, 0);
  HEGEL_ASSERT (err == 0, "set_rate(%lu) = %d", f, err);

  HEGEL_ASSERT (si514_get_muldiv (&data, &got) == 0, "get_muldiv failed");
  snprintf (buf, sizeof buf, "read hs=%u ls=%u m_int=%u m_frac=%u",
            got.hs_div, got.ls_div_bits, got.m_int, got.m_frac);
  hegel_note (tc, buf);
  HEGEL_ASSERT (got.hs_div == want.hs_div && got.ls_div_bits == want.ls_div_bits,
                "dividers do not survive the registers (f=%lu): hs %u->%u ls %u->%u",
                f, want.hs_div, got.hs_div, want.ls_div_bits, got.ls_div_bits);
  HEGEL_ASSERT (got.m_int == want.m_int && got.m_frac == want.m_frac,
                "multiplier does not survive the registers (f=%lu)", f);

  unsigned long back = si514_recalc_rate (&data.hw, 0);
  long long diff = (long long)back - (long long)f;
  HEGEL_ASSERT (diff >= -1 && diff <= 1, "set_rate(%lu) then recalc says %lu", f, back);

  int prep = si514_is_prepared (&data.hw);
  HEGEL_ASSERT (prep == (int)oe, "output enable %d after set_rate, was %d", prep, (int)oe);
}

int main (void)
{
  hegel_run_test_n (test_si514_set_recalc, 1500);
  return 0;
}
