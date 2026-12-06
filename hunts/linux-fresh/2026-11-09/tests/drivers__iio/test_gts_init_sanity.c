/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract of devm_iio_init_iio_gts() (kernel-doc + sanity checks):
** gains, times, selectors and multipliers must be positive (time and
** selectors >= 0, gains and multipliers > 0), "the total gain (maximum
** gain * maximum time multiplier) must not overflow int", and at least one
** table must be non-empty.  Model: -EINVAL for a bad entry (times are
** checked before gains), -EOVERFLOW for an overflowing product, else 0 --
** and on 0, max_scale is int*1e9+nano and every table is readable.
** Zero times with a non-empty gain table is test_gts_no_time_table.c. */
#include <stdlib.h>
#include "gts_gen.h"

static int draw_field (hegel_testcase * tc, int lo_valid)
{
  switch (hegel_draw_int (tc, 0, 7)) {
  case 0: return hegel_draw_int (tc, -3, lo_valid);
  case 1: return hegel_draw_int (tc, 1, INT_MAX);
  case 2: return hegel_draw_int (tc, 1 << 15, 1 << 17);
  default: return hegel_draw_int (tc, 1, 4096);
  }
}

static void test_sanity (hegel_testcase * tc)
{
  struct gts_cfg * c = hegel_alloc (tc, sizeof *c);
  struct iio_gts gts;
  int want = 0, ret, bad_t = 0, bad_g = 0, ovf = 0;
  char note[64];

  c->nt = hegel_draw_int (tc, 0, GTS_MAXT);
  c->ng = c->nt ? hegel_draw_int (tc, 0, GTS_MAXG) : 0;
  for (int i = 0; i < c->nt; i++) {
    c->t[i].time_us = hegel_draw_int (tc, 0, 9) ? hegel_draw_int (tc, 0, 1000000)
                                                : hegel_draw_int (tc, -2, 0);
    c->t[i].sel = hegel_draw_int (tc, 0, 9) ? hegel_draw_int (tc, 0, 16) : -1;
    c->t[i].mul = draw_field (tc, 0);
    if (c->t[i].sel < 0 || c->t[i].time_us < 0 || c->t[i].mul <= 0) bad_t = 1;
  }
  for (int i = 0; i < c->ng; i++) {
    c->g[i].gain = draw_field (tc, 0);
    c->g[i].sel = hegel_draw_int (tc, 0, 9) ? hegel_draw_int (tc, 0, 16) : -1;
    if (c->g[i].sel < 0 || c->g[i].gain <= 0) bad_g = 1;
  }
  for (int i = 0; i < c->ng; i++)
    for (int j = 0; j < c->nt; j++)
      if ((long long)c->g[i].gain * c->t[j].mul > INT_MAX) ovf = 1;
  c->max_int = hegel_draw_int (tc, 0, INT_MAX);
  c->max_nano = hegel_draw_int (tc, 0, 999999999);
  gts_note_cfg (tc, c);

  if (c->ng == 0 && c->nt == 0) want = -EINVAL;
  else if (bad_t || bad_g) want = -EINVAL;
  else if (ovf) want = -EOVERFLOW;
  snprintf (note, sizeof note, "model wants %d", want);
  hegel_note (tc, note);

  ret = gts_init (c, &gts);
  HEGEL_ASSERT (ret == want, "devm_iio_init_iio_gts returned %d, model %d", ret, want);
  if (ret == 0) {
    const int * vals;
    int type, len;
    HEGEL_ASSERT (gts.max_scale == gts_model_max (c), "max_scale %llu want %llu",
                  (unsigned long long)gts.max_scale, (unsigned long long)gts_model_max (c));
    HEGEL_ASSERT (iio_gts_avail_times (&gts, &vals, &type, &len) == IIO_AVAIL_LIST
                  && len >= 2 && len <= 2 * c->nt, "avail_times length %d", len);
    for (int i = 0; i < len; i++) (void)*(volatile const int *)&vals[i];
    if (c->ng) {
      HEGEL_ASSERT (iio_gts_all_avail_scales (&gts, &vals, &type, &len) == IIO_AVAIL_LIST
                    && len >= 2 && len <= 2 * c->ng * c->nt, "all scales length %d", len);
      for (int i = 0; i < len; i++) (void)*(volatile const int *)&vals[i];
    }
    iio_gts_purge_avail_tables (&gts);
  }
}

int main (void)
{
  hegel_run_test_n (test_sanity, 2000);
  return 0;
}
