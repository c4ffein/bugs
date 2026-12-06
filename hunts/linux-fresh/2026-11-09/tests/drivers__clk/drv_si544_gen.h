/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Generators for the clk-si544.c tests.  Include AFTER "clk-si544.c" (uses
** its macros and chip descriptors).  Frequencies are biased toward the
** places where the divider search changes regime: the LS_DIV threshold
** MIN_HSDIV_FREQ and the FVCO_MIN / k boundaries where HS_DIV steps. */
#ifndef DRV_SI544_GEN_H
#define DRV_SI544_GEN_H

static const struct si544_clk_desc *const drv_si544_chips[] = {
  &clk_si544a_info, &clk_si544b_info, &clk_si544c_info,
  &clk_si549a_info, &clk_si549b_info, &clk_si549c_info,
};
static const char *const drv_si544_chip_names[] = {
  "si544a", "si544b", "si544c", "si549a", "si549b", "si549c",
};

static const struct si544_clk_desc *drv_si544_draw_chip (hegel_testcase *tc, int *idx)
{
  int i = hegel_draw_int (tc, 0, (int)ARRAY_SIZE (drv_si544_chips) - 1);
  if (idx) *idx = i;
  return drv_si544_chips[i];
}

/* A valid output frequency for chip c: in [SI544_MIN_FREQ, c->max_freq]. */
static unsigned long drv_si544_draw_freq (hegel_testcase *tc, const struct si544_clk_desc *c)
{
  int64_t lo = SI544_MIN_FREQ, hi = (int64_t)c->max_freq, f;
  int mode = hegel_draw_int (tc, 0, 3);

  switch (mode) {
  case 0:
    f = hegel_draw_i64 (tc, lo, hi);
    break;
  case 1: /* around the "HS divider only" threshold */
    f = (int64_t)MIN_HSDIV_FREQ + hegel_draw_i64 (tc, -64, 64);
    break;
  case 2: { /* around FVCO_MIN / k, where the minimal HS_DIV steps */
    int64_t k = hegel_draw_bool (tc) ? hegel_draw_i64 (tc, 5, 64)
                                     : hegel_draw_i64 (tc, 5, (int64_t)HS_DIV_MAX * 32);
    f = (int64_t)(FVCO_MIN / (uint64_t)k) + hegel_draw_i64 (tc, -3, 3);
    break;
  }
  default: /* range edges */
    f = hegel_draw_bool (tc) ? lo + hegel_draw_i64 (tc, 0, 1000)
                             : hi - hegel_draw_i64 (tc, 0, 1000);
    break;
  }
  hegel_assume (tc, f >= lo && f <= hi);
  return (unsigned long)f;
}

#endif
