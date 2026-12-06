/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contracts of the small gts lookups, on hand-built descriptors (tables
** may be unsorted and hold duplicates; no init needed):
**   iio_find_closest_gain_low(): the largest table gain <= gain; exact
**     match -> in_range true; none lower -> -EINVAL, in_range false;
**     otherwise in_range = some table gain is bigger.
**   iio_gts_get_min_gain(): smallest gain, -EINVAL on an empty table.
**   iio_gts_find_sel_by_gain() / _find_gain_by_sel(): first match / -EINVAL.
**   iio_gts_get_total_gain(): gain * mul(time); the bare gain when there is
**     no time table; -EINVAL for an unsupported gain or time.
**   iio_gts_total_gain_to_scale() and iio_gts_get_scale(): floor(max/T)
**     split into int + nano. */
#include <stdlib.h>
#include "gts_gen.h"

static void test_lookups (hegel_testcase * tc)
{
  struct iio_gain_sel_pair * g = hegel_alloc (tc, sizeof (*g) * GTS_MAXG);
  struct iio_itime_sel_mul * t = hegel_alloc (tc, sizeof (*t) * GTS_MAXT);
  struct iio_gts gts;
  int ng = hegel_draw_int (tc, 0, GTS_MAXG), nt = hegel_draw_int (tc, 0, GTS_MAXT);
  int q, r, si, sn;
  bool in_range;
  u64 max;

  for (int i = 0; i < ng; i++) {
    g[i].gain = hegel_draw_int (tc, 1, hegel_draw_int (tc, 0, 1) ? 64 : 1 << 20);
    g[i].sel = hegel_draw_int (tc, 0, 15);
  }
  for (int i = 0; i < nt; i++) {
    t[i].time_us = hegel_draw_int (tc, 0, 1000);
    t[i].sel = hegel_draw_int (tc, 0, 15);
    t[i].mul = hegel_draw_int (tc, 1, 1024);
  }
  memset (&gts, 0, sizeof gts);
  gts.hwgain_table = g; gts.num_hwgain = ng;
  gts.itime_table = t; gts.num_itime = nt;
  gts.max_scale = max = (u64)hegel_draw_int (tc, 0, INT_MAX) * 1000000000ULL
                        + (u64)hegel_draw_int (tc, 0, 999999999);

  /* closest_gain_low */
  q = hegel_draw_int (tc, -5, (1 << 20) + 5);
  {
    int best = -1, bigger = 0, exact = 0;
    for (int i = 0; i < ng; i++) {
      if (g[i].gain == q) exact = 1;
      if (g[i].gain < q && g[i].gain > best) best = g[i].gain;
      if (g[i].gain > q) bigger = 1;
    }
    in_range = !exact;
    r = iio_find_closest_gain_low (&gts, q, &in_range);
    if (exact)
      HEGEL_ASSERT (r == q && in_range, "closest_low(%d) exact: got %d in_range %d", q, r, in_range);
    else if (best < 0)
      HEGEL_ASSERT (r == -EINVAL && !in_range, "closest_low(%d) none lower: got %d in_range %d",
                    q, r, in_range);
    else
      HEGEL_ASSERT (r == best && in_range == (bool)bigger,
                    "closest_low(%d): got %d in_range %d, want %d in_range %d", q, r, in_range,
                    best, bigger);
  }

  /* min gain */
  r = iio_gts_get_min_gain (&gts);
  if (ng == 0) {
    HEGEL_ASSERT (r == -EINVAL, "min gain of empty table %d", r);
  } else {
    int m = g[0].gain;
    for (int i = 1; i < ng; i++) if (g[i].gain < m) m = g[i].gain;
    HEGEL_ASSERT (r == m, "min gain %d want %d", r, m);
  }

  /* sel <-> gain, first match */
  for (int k = 0; k < 2; k++) {
    int want = -EINVAL, s = hegel_draw_int (tc, -1, 16);
    for (int i = ng - 1; i >= 0; i--) if (g[i].sel == s) want = g[i].gain;
    HEGEL_ASSERT (iio_gts_find_gain_by_sel (&gts, s) == want, "gain_by_sel(%d) want %d", s, want);
    want = -EINVAL;
    for (int i = ng - 1; i >= 0; i--) if (g[i].gain == q) want = g[i].sel;
    HEGEL_ASSERT (iio_gts_find_sel_by_gain (&gts, q) == want, "sel_by_gain(%d) want %d", q, want);
  }

  /* total gain */
  {
    int gain = ng && hegel_draw_int (tc, 0, 3) ? g[hegel_draw_int (tc, 0, ng - 1)].gain : q;
    int time = nt && hegel_draw_int (tc, 0, 3) ? t[hegel_draw_int (tc, 0, nt - 1)].time_us
                                               : hegel_draw_int (tc, -1, 1001);
    int valid = 0, want;
    for (int i = 0; i < ng; i++) if (g[i].gain == gain) valid = 1;
    if (!valid) want = -EINVAL;
    else if (nt == 0) want = gain;
    else {
      want = -EINVAL;
      for (int i = nt - 1; i >= 0; i--) if (t[i].time_us == time) want = gain * t[i].mul;
    }
    r = iio_gts_get_total_gain (&gts, gain, time);
    HEGEL_ASSERT (r == want, "total_gain(%d, %d) = %d want %d", gain, time, r, want);
    if (want > 0) {
      int msi, msn;
      gts_model_scale (max, (u64)want, &msi, &msn);
      r = iio_gts_get_scale (&gts, gain, time, &si, &sn);
      HEGEL_ASSERT (r == 0 && si == msi && sn == msn,
                    "get_scale(%d,%d) ret %d %d.%09d want %d.%09d", gain, time, r, si, sn, msi, msn);
    }
  }

  /* total gain -> scale for any positive total */
  {
    int T = hegel_draw_int (tc, 0, 1) ? hegel_draw_int (tc, 1, 1 << 16) : hegel_draw_int (tc, 1, INT_MAX);
    int msi, msn;
    gts_model_scale (max, (u64)T, &msi, &msn);
    r = iio_gts_total_gain_to_scale (&gts, T, &si, &sn);
    HEGEL_ASSERT (r == 0 && si == msi && sn == msn, "total_gain_to_scale(%d) ret %d %d.%09d want %d.%09d",
                  T, r, si, sn, msi, msn);
  }
}

int main (void)
{
  hegel_run_test_n (test_lookups, 2000);
  return 0;
}
