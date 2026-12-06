/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Differential: iio_gts_find_gain_sel_for_scale_using_time() and
** iio_gts_find_gain_time_sel_for_scale() against an exact u64 model of
** their documented contract:
**   lin = scale_int * 1e9 + scale_nano;  invalid if 0 or > max_scale
**   total = floor(max_scale / lin);  gain = total / mul(time)
**   success iff gain * mul == total and gain is in the HW-gain table
**   "Return: 0 on success. -EINVAL if gain matching the parameters is not
**   found."
**
** Suspect: iio_gts_get_gain() returns div64_u64(max, scale) as an int.
** For a small scale against a large max_scale the u64 quotient exceeds
** INT_MAX: it is either negative after truncation (and leaks out of
** iio_gts_find_gain_sel_for_scale_using_time() as a bogus errno), or
** wraps to a small positive value that can match a real gain, so a scale
** no pair can produce is accepted and mapped to the wrong selectors.  The
** "wrap" scale mode aims at that: total = T + k * 2^32. */
#include <stdlib.h>
#include "gts_gen.h"

/* model: gain index for (time idx, lin) or -1 */
static int model_find (const struct gts_cfg * c, int ti, u64 max, u64 lin)
{
  u64 total, gain;
  if (lin == 0 || lin > max) return -1;
  total = max / lin;
  gain = total / (u64)c->t[ti].mul;
  if (gain == 0 || gain * (u64)c->t[ti].mul != total || gain > INT_MAX) return -1;
  return gts_model_gain_idx (c, (long long)gain);
}

static void test_find (hegel_testcase * tc)
{
  struct gts_cfg * c = hegel_alloc (tc, sizeof *c);
  struct iio_gts gts;
  int mode, si, sn, ret, gsel, tsel, ti;
  u64 max, lin;
  char note[200];

  gts_gen_cfg (tc, c, 1, GTS_MAXG, 1, GTS_MAXT);
  mode = hegel_draw_int (tc, 0, 3);
  if (mode == 2)
    c->max_int = hegel_draw_int (tc, 5, INT_MAX);
  max = gts_model_max (c);

  switch (mode) {
  case 0:
    lin = (u64)hegel_draw_int (tc, 0, 3) * 1000000000ULL + (u64)hegel_draw_int (tc, 0, 999999999);
    break;
  case 1: {
    int gi = hegel_draw_int (tc, 0, c->ng - 1), t = hegel_draw_int (tc, 0, c->nt - 1);
    u64 T = (u64)c->g[gi].gain * (u64)c->t[t].mul;
    long long j = hegel_draw_int (tc, -2, 2);
    lin = max / T;
    if (j < 0 && lin < (u64)-j) lin = 0; else lin += j;
    break;
  }
  case 2: {
    int gi = hegel_draw_int (tc, 0, c->ng - 1), t = hegel_draw_int (tc, 0, c->nt - 1);
    u64 T = (u64)c->g[gi].gain * (u64)c->t[t].mul;
    u64 q = T + ((u64)hegel_draw_int (tc, 1, 4) << 32);
    if (hegel_draw_int (tc, 0, 1)) q = T + (1ULL << 31);     /* negative after (int) */
    lin = q <= max ? max / q : 1;
    break;
  }
  default:
    lin = (u64)hegel_draw_int (tc, 0, c->max_int) * 1000000000ULL
          + (u64)hegel_draw_int (tc, 0, 999999999);
    break;
  }
  if (lin / 1000000000ULL > INT_MAX) lin = max;
  si = (int)(lin / 1000000000ULL);
  sn = (int)(lin % 1000000000ULL);

  gts_note_cfg (tc, c);
  snprintf (note, sizeof note, "scale %d.%09d (mode %d, lin %llu, max/lin %llu)", si, sn, mode,
            (unsigned long long)lin, lin ? (unsigned long long)(max / lin) : 0ULL);
  hegel_note (tc, note);

  ret = gts_init (c, &gts);
  HEGEL_ASSERT (ret == 0, "init of a valid configuration failed: %d", ret);

  /* per time selector */
  for (ti = 0; ti < c->nt; ti++) {
    int mg = model_find (c, ti, max, lin);
    gsel = -12345;
    ret = iio_gts_find_gain_sel_for_scale_using_time (&gts, c->t[ti].sel, si, sn, &gsel);
    HEGEL_ASSERT (ret == 0 || ret == -EINVAL,
                  "find_gain_sel_for_scale_using_time(tsel %d) returned %d, not 0/-EINVAL",
                  c->t[ti].sel, ret);
    HEGEL_ASSERT ((ret == 0) == (mg >= 0),
                  "time sel %d: kernel ret %d gain_sel %d, model %s gain %d", c->t[ti].sel,
                  ret, gsel, mg >= 0 ? "finds" : "finds no", mg >= 0 ? c->g[mg].gain : -1);
    if (mg >= 0)
      HEGEL_ASSERT (gsel == c->g[mg].sel, "gain sel %d, model %d", gsel, c->g[mg].sel);
  }

  /* first time (in table order) that works */
  {
    int mt = -1, mg = -1;
    for (ti = 0; ti < c->nt && mt < 0; ti++) {
      mg = model_find (c, ti, max, lin);
      if (mg >= 0) mt = ti;
    }
    gsel = tsel = -12345;
    ret = iio_gts_find_gain_time_sel_for_scale (&gts, si, sn, &gsel, &tsel);
    HEGEL_ASSERT ((ret == 0) == (mt >= 0), "find_gain_time_sel: ret %d, model %s", ret,
                  mt >= 0 ? "has a match" : "has none");
    if (mt >= 0)
      HEGEL_ASSERT (gsel == c->g[mg].sel && tsel == c->t[mt].sel,
                    "selectors %d/%d, model %d/%d", gsel, tsel, c->g[mg].sel, c->t[mt].sel);
    else
      HEGEL_ASSERT (ret == -EINVAL, "no match must be -EINVAL, got %d", ret);
  }
  iio_gts_purge_avail_tables (&gts);
}

int main (void)
{
  hegel_run_test_n (test_find, 2000);
  return 0;
}
