/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* dmc_g12_get_freq_quick (drivers/perf/amlogic/meson_g12_ddr_pmu.c)
** "calculate ddr clock" from the PLL register, in Hz: it starts from
** DEFAULT_XTAL_FREQ / 1000 (kHz, "avoid overflow") and multiplies back by
** 1000 only on the n != 0 path, so for n == 0 it returns 24000 - the
** crystal in kHz, a value 1000x too small, which counter_enable then
** programs (/10) as the 100 ms timer period.  Out-of-table OD codes (5..7)
** leave od_div at 0xfff, giving a few kHz instead of an error.
** Properties, for every PLL register value:
**  - the result is in Hz on every path (a whole number of kHz), and with
**    n == 0 (no divider programmed) it is the crystal itself, 24000000;
**  - for n != 0 and a legal OD code it is 24 MHz * m / n / 2^od1 / od_div
**    with the kHz truncation (a regression pin of the current formula). */
#include "h24_ddr.h"

static void test_freq (hegel_testcase *tc)
{
  u32 val = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  struct dmc_info info = { 0 };
  unsigned long f;
  unsigned m = val & 0x1ff, n = (val >> 10) & 0x1f, od = (val >> 16) & 7;
  unsigned od1 = ((val >> 19) & 1) ? 2 : 1;
  static const unsigned divs[] = { 2, 3, 4, 6, 8 };
  char note[96];

  h_pll = val;
  info.pll_reg = &h_pll;
  f = dmc_g12_get_freq_quick (&info);
  snprintf (note, sizeof note, "pll=0x%08x m=%u n=%u od=%u od1=%u -> %lu Hz", val, m, n, od, od1,
            f);
  hegel_note (tc, note);

  HEGEL_ASSERT (f % 1000 == 0, "frequency %lu is not in whole kHz", f);
  if (n == 0) {
    HEGEL_ASSERT (f == DEFAULT_XTAL_FREQ, "n == 0: returned %lu, the crystal is %lu Hz", f,
                  DEFAULT_XTAL_FREQ);
  } else if (od < 5) {
    unsigned long khz = ((24000ul * m) / n >> od1) / divs[od];
    HEGEL_ASSERT (f == khz * 1000, "returned %lu, formula gives %lu", f, khz * 1000);
  }
}

int main (void)
{
  hegel_run_test_n (test_freq, 1000);
  return 0;
}
