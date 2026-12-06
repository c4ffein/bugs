/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Frequency generator for the clk-si514.c tests.  Include AFTER
** "clk-si514.c".  Biased toward the LS_DIV threshold FVCO_MIN / HS_DIV_MAX
** and the FVCO_MIN / (2k) points where the even HS_DIV steps. */
#ifndef DRV_SI514_GEN_H
#define DRV_SI514_GEN_H

static unsigned long drv_si514_draw_freq (hegel_testcase *tc)
{
  int64_t lo = SI514_MIN_FREQ, hi = SI514_MAX_FREQ, f;

  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    f = hegel_draw_i64 (tc, lo, hi);
    break;
  case 1:
    f = (int64_t)(FVCO_MIN / HS_DIV_MAX) + hegel_draw_i64 (tc, -64, 64);
    break;
  case 2: {
    int64_t k = hegel_draw_bool (tc) ? hegel_draw_i64 (tc, 5, 64)
                                     : hegel_draw_i64 (tc, 5, (int64_t)HS_DIV_MAX * 16);
    f = (int64_t)((FVCO_MIN / 2) / (uint64_t)k) + hegel_draw_i64 (tc, -3, 3);
    break;
  }
  default:
    f = hegel_draw_bool (tc) ? lo + hegel_draw_i64 (tc, 0, 1000)
                             : hi - hegel_draw_i64 (tc, 0, 1000);
    break;
  }
  hegel_assume (tc, f >= lo && f <= hi);
  return (unsigned long)f;
}

#endif
