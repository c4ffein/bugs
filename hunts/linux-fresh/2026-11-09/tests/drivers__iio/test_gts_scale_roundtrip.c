/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (read-back): a scale the helper reports for a supported
** (HW-gain, integration time) pair -- iio_gts_get_scale(), the value a
** light-sensor driver shows in in_illuminance_scale and lists in
** scale_available -- is accepted back by
** iio_gts_find_gain_time_sel_for_scale(), and the selectors it returns
** give that same scale again.  This is what "cat scale_available; echo
** one of them > scale" relies on.
**
** Two runs:
**   run 1 (general): any valid configuration.
**     Suspect: the scale is floor(max/T) in nano units and the inverse is
**     floor(max/scale); when T is large against max (about T^2 > max) the
**     inverse lands on T+1.. and no pair matches, so an advertised scale
**     is refused with -EINVAL.  Expected red if that holds.
**   run 2 (exact): max_scale is an exact multiple of the pair's total
**     gain, so floor is exact and the round trip must succeed (green). */
#include <stdlib.h>
#include "gts_gen.h"

static void check_roundtrip (hegel_testcase * tc, struct gts_cfg * c, int gi, int ti, int exact)
{
  struct iio_gts gts;
  int ret, si, sn, gsel = -1, tsel = -1, gain, time, msi, msn, si2, sn2;
  u64 T = (u64)c->g[gi].gain * (u64)c->t[ti].mul;
  char note[160];

  gts_note_cfg (tc, c);
  snprintf (note, sizeof note, "pair gain=%d time=%dus total=%llu", c->g[gi].gain,
            c->t[ti].time_us, (unsigned long long)T);
  hegel_note (tc, note);

  ret = gts_init (c, &gts);
  HEGEL_ASSERT (ret == 0, "init of a valid configuration failed: %d", ret);

  ret = iio_gts_get_scale (&gts, c->g[gi].gain, c->t[ti].time_us, &si, &sn);
  HEGEL_ASSERT (ret == 0, "get_scale of a supported pair returned %d", ret);
  gts_model_scale (gts_model_max (c), T, &msi, &msn);
  HEGEL_ASSERT (si == msi && sn == msn, "get_scale %d.%09d, model %d.%09d", si, sn, msi, msn);
  if (si == 0 && sn == 0) {           /* a zero scale is refused by design */
    iio_gts_purge_avail_tables (&gts);
    return;
  }

  ret = iio_gts_find_gain_time_sel_for_scale (&gts, si, sn, &gsel, &tsel);
  HEGEL_ASSERT (ret == 0, "reported scale %d.%09d not accepted back (ret %d)", si, sn, ret);
  gain = iio_gts_find_gain_by_sel (&gts, gsel);
  time = iio_gts_find_int_time_by_sel (&gts, tsel);
  HEGEL_ASSERT (gain > 0 && time >= 0, "selectors %d/%d do not map back (%d, %d)",
                gsel, tsel, gain, time);
  ret = iio_gts_get_scale (&gts, gain, time, &si2, &sn2);
  HEGEL_ASSERT (ret == 0 && si2 == si && sn2 == sn,
                "scale %d.%09d mapped to gain %d time %d whose scale is %d.%09d (ret %d)",
                si, sn, gain, time, si2, sn2, ret);
  if (exact) {
    int tg = iio_gts_get_total_gain (&gts, gain, time);
    HEGEL_ASSERT ((u64)tg == T, "exact case: found total gain %d, want %llu", tg,
                  (unsigned long long)T);
  }
  iio_gts_purge_avail_tables (&gts);
}

static void test_general (hegel_testcase * tc)
{
  struct gts_cfg * c = hegel_alloc (tc, sizeof *c);
  int gi, ti;
  gts_gen_cfg (tc, c, 1, GTS_MAXG, 1, GTS_MAXT);
  gi = hegel_draw_int (tc, 0, c->ng - 1);
  ti = hegel_draw_int (tc, 0, c->nt - 1);
  check_roundtrip (tc, c, gi, ti, 0);
}

static void test_exact (hegel_testcase * tc)
{
  struct gts_cfg * c = hegel_alloc (tc, sizeof *c);
  int gi, ti;
  u64 T, kmax, k, max;
  gts_gen_cfg (tc, c, 1, GTS_MAXG, 1, GTS_MAXT);
  gi = hegel_draw_int (tc, 0, c->ng - 1);
  ti = hegel_draw_int (tc, 0, c->nt - 1);
  T = (u64)c->g[gi].gain * (u64)c->t[ti].mul;
  kmax = ((u64)INT_MAX * 1000000000ULL + 999999999ULL) / T;
  if (hegel_draw_int (tc, 0, 1))
    k = hegel_draw_u64 (tc, 1, kmax < 100000 ? kmax : 100000);
  else
    k = hegel_draw_u64 (tc, 1, kmax);
  max = k * T;
  c->max_int = (int)(max / 1000000000ULL);
  c->max_nano = (int)(max % 1000000000ULL);
  check_roundtrip (tc, c, gi, ti, 1);
}

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_general, 1000);
  r |= hegel_run_test_result_n (test_exact, 1000);
  return r;
}
