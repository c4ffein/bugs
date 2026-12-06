/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property: the availability tables devm_iio_init_iio_gts() builds match a
** model computed from the gain and time tables.
**   - avail_times: the sorted distinct integration times, as INT_PLUS_MICRO
**   - avail_scales_for_time(t): for gains sorted ascending, floor(max/(g*mul))
**   - all_avail_scales: non-increasing, and the same SET as every per-pair
**     scale (uniqueness is test_gts_all_scales_unique.c)
** At least one integration time (zero times is test_gts_no_time_table.c). */
#include <stdlib.h>
#include <string.h>
#include "gts_gen.h"

static int cmp_int (const void * a, const void * b)
{
  int x = *(const int *)a, y = *(const int *)b;
  return x < y ? -1 : x > y;
}

static int scale_in (const int * tab, int n_pairs, int si, int sn)
{
  for (int i = 0; i < n_pairs; i++)
    if (tab[2 * i] == si && tab[2 * i + 1] == sn) return 1;
  return 0;
}

static void test_avail_tables (hegel_testcase * tc)
{
  struct gts_cfg * c = hegel_alloc (tc, sizeof *c);
  struct iio_gts gts;
  const int * vals;
  int type, len, ret;
  u64 max;

  gts_gen_cfg (tc, c, 0, GTS_MAXG, 1, GTS_MAXT);
  gts_note_cfg (tc, c);
  max = gts_model_max (c);

  ret = gts_init (c, &gts);
  HEGEL_ASSERT (ret == 0, "init of a valid configuration failed: %d", ret);

  /* times */
  {
    int sorted[GTS_MAXT];
    for (int i = 0; i < c->nt; i++) sorted[i] = c->t[i].time_us;
    qsort (sorted, c->nt, sizeof (int), cmp_int);
    ret = iio_gts_avail_times (&gts, &vals, &type, &len);
    HEGEL_ASSERT (ret == IIO_AVAIL_LIST, "avail_times returned %d", ret);
    HEGEL_ASSERT (type == IIO_VAL_INT_PLUS_MICRO, "avail_times type %d", type);
    HEGEL_ASSERT (len == 2 * c->nt, "avail_times length %d, want %d", len, 2 * c->nt);
    for (int i = 0; i < c->nt; i++) {
      HEGEL_ASSERT (vals[2 * i] == sorted[i] / 1000000 && vals[2 * i + 1] == sorted[i] % 1000000,
                    "time %d: got %d.%06d want %d us", i, vals[2 * i], vals[2 * i + 1], sorted[i]);
    }
  }

  /* per-time scale tables */
  for (int t = 0; t < c->nt; t++) {
    int gains[GTS_MAXG];
    for (int i = 0; i < c->ng; i++) gains[i] = c->g[i].gain;
    qsort (gains, c->ng, sizeof (int), cmp_int);
    ret = iio_gts_avail_scales_for_time (&gts, c->t[t].time_us, &vals, &type, &len);
    HEGEL_ASSERT (ret == IIO_AVAIL_LIST, "avail_scales_for_time(%d) returned %d",
                  c->t[t].time_us, ret);
    HEGEL_ASSERT (type == IIO_VAL_INT_PLUS_NANO, "scale type %d", type);
    HEGEL_ASSERT (len == 2 * c->ng, "per-time length %d want %d", len, 2 * c->ng);
    for (int i = 0; i < c->ng; i++) {
      int si, sn;
      gts_model_scale (max, (u64)gains[i] * (u64)c->t[t].mul, &si, &sn);
      HEGEL_ASSERT (vals[2 * i] == si && vals[2 * i + 1] == sn,
                    "time %d gain %d: got %d.%09d want %d.%09d", c->t[t].time_us, gains[i],
                    vals[2 * i], vals[2 * i + 1], si, sn);
    }
  }

  /* combined table */
  ret = iio_gts_all_avail_scales (&gts, &vals, &type, &len);
  if (c->ng == 0) {
    HEGEL_ASSERT (ret < 0, "all_avail_scales with no gains returned %d", ret);
  } else {
    int * model = hegel_alloc (tc, sizeof (int) * 2 * GTS_MAXG * GTS_MAXT);
    int nm = 0;
    HEGEL_ASSERT (ret == IIO_AVAIL_LIST, "all_avail_scales returned %d", ret);
    HEGEL_ASSERT (type == IIO_VAL_INT_PLUS_NANO, "all scales type %d", type);
    HEGEL_ASSERT (len > 0 && len % 2 == 0 && len <= 2 * c->ng * c->nt,
                  "all scales length %d (ng=%d nt=%d)", len, c->ng, c->nt);
    for (int t = 0; t < c->nt; t++)
      for (int g = 0; g < c->ng; g++) {
        int si, sn;
        gts_model_scale (max, (u64)c->g[g].gain * (u64)c->t[t].mul, &si, &sn);
        if (!scale_in (model, nm, si, sn)) {
          model[2 * nm] = si; model[2 * nm + 1] = sn; nm++;
        }
      }
    for (int i = 1; i < len / 2; i++)
      HEGEL_ASSERT (gts_cmp_scale_desc (&vals[2 * (i - 1)], &vals[2 * i]) <= 0,
                    "all scales not sorted (descending) at %d: %d.%09d then %d.%09d", i,
                    vals[2 * (i - 1)], vals[2 * (i - 1) + 1], vals[2 * i], vals[2 * i + 1]);
    for (int i = 0; i < len / 2; i++)
      HEGEL_ASSERT (scale_in (model, nm, vals[2 * i], vals[2 * i + 1]),
                    "all scales lists %d.%09d, which no gain/time pair gives",
                    vals[2 * i], vals[2 * i + 1]);
    for (int i = 0; i < nm; i++)
      HEGEL_ASSERT (scale_in (vals, len / 2, model[2 * i], model[2 * i + 1]),
                    "all scales misses %d.%09d", model[2 * i], model[2 * i + 1]);
  }

  iio_gts_purge_avail_tables (&gts);
}

int main (void)
{
  hegel_run_test_n (test_avail_tables, 1000);
  return 0;
}
