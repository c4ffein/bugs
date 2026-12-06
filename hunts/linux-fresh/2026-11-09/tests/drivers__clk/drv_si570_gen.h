/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Generators and a brute-force oracle for the clk-si570.c tests.  Include
** AFTER "clk-si570.c".  Frequencies are biased toward FDCO_MIN / (hs * n1)
** and FDCO_MAX / (hs * n1), the edges of each legal divider pair. */
#ifndef DRV_SI570_GEN_H
#define DRV_SI570_GEN_H

static const unsigned int drv_si570_hs[] = { 4, 5, 6, 7, 9, 11 };

/* Legal N1: 1 or an even number up to 128 (datasheet; si570_calc_divs
** steps 1, 2, 4, ...). */
static int drv_si570_n1_legal (unsigned int n1)
{
  return n1 == 1 || (n1 >= 2 && n1 <= 128 && (n1 & 1) == 0);
}

static unsigned int drv_si570_draw_n1 (hegel_testcase *tc)
{
  /* small N1 half the time: the high-frequency edges live there */
  int k = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, 2) : hegel_draw_int (tc, 0, 64);
  return k == 0 ? 1 : (unsigned int)(2 * k);
}

/* A frequency in [lo, hi]. */
static unsigned long drv_si570_draw_freq (hegel_testcase *tc, uint64_t lo, uint64_t hi)
{
  int64_t f;

  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    f = (int64_t)hegel_draw_u64 (tc, lo, hi);
    break;
  case 1:
  case 2: {
    unsigned int hs = drv_si570_hs[hegel_draw_int (tc, 0, 5)];
    unsigned int n1 = drv_si570_draw_n1 (tc);
    uint64_t edge = hegel_draw_bool (tc) ? (uint64_t)FDCO_MIN : (uint64_t)FDCO_MAX;
    uint64_t d = (uint64_t)hs * n1;
    f = (int64_t)(edge / d) + hegel_draw_i64 (tc, -2, 2);
    break;
  }
  default: /* the top of the range, where rfreq * frequency is largest */
    f = (int64_t)hi - (int64_t)hegel_draw_u64 (tc, 0, 40000000);
    break;
  }
  hegel_assume (tc, f >= (int64_t)lo && f <= (int64_t)hi);
  return (unsigned long)f;
}

/* Factory crystal: nominally 114.285 MHz, +-2000 ppm here. */
static u64 drv_si570_draw_fxtal (hegel_testcase *tc)
{
  return hegel_draw_u64 (tc, 114056430ULL, 114513570ULL);
}

/* Oracle: the smallest legal FDCO for f, or 0 when none exists. */
static u64 drv_si570_best_fdco (unsigned long f, unsigned int *hs_out, unsigned int *n1_out)
{
  u64 best = 0;
  for (size_t i = 0; i < ARRAY_SIZE (drv_si570_hs); i++)
    for (unsigned int n1 = 1; n1 <= 128; n1++) {
      if (!drv_si570_n1_legal (n1)) continue;
      u64 fdco = (u64)f * drv_si570_hs[i] * n1;
      if (fdco >= (u64)FDCO_MIN && fdco <= (u64)FDCO_MAX && (best == 0 || fdco < best)) {
        best = fdco;
        if (hs_out) *hs_out = drv_si570_hs[i];
        if (n1_out) *n1_out = n1;
      }
    }
  return best;
}

/* Whether the driver's own si570_calc_divs finds dividers for f (its
** success does not depend on fxtal). */
static int drv_si570_divisible (unsigned long f)
{
  struct clk_si570 scratch;
  u64 rfreq;
  unsigned int n1, hs;

  memset (&scratch, 0, sizeof scratch);
  scratch.fxtal = 114285000ULL;
  return si570_calc_divs (f, &scratch, &rfreq, &n1, &hs) == 0;
}

static void drv_si570_init (struct clk_si570 *data, struct i2c_client *client,
                            const struct clk_si570_info *info, u64 fxtal)
{
  memset (data, 0, sizeof *data);
  memset (client, 0, sizeof *client);
  memset (&drv_fake_regmap, 0, sizeof drv_fake_regmap);
  data->regmap = &drv_fake_regmap;
  data->i2c_client = client;
  data->info = info;
  data->fxtal = fxtal;
}

#endif
