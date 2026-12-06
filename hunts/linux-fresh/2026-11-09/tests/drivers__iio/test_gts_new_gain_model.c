/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Differential: the "keep the scale when the integration time changes"
** helpers against a u64 model of their kernel-doc:
**   iio_gts_find_new_gain_by_old_gain_time(old_gain, old_time, new_time)
**   iio_gts_find_new_gain_sel_by_old_gain_time(old_gain, old_tsel, new_tsel)
**     scale = floor(max / (old_gain * mul_old)); total = floor(max / scale)
**     new_gain = total / mul_new; 0 iff exact and supported; on failure
**     new_gain is -1 when nothing could be computed, else the floored gain
**   iio_gts_find_new_gain_by_gain_time_min(): 0 and a supported gain
**     whenever a gain could be computed: the exact one, else the closest
**     lower supported gain (in_range = a bigger gain exists), else the
**     minimum gain (in_range false); -EINVAL only when none could be
**     computed.
** old_gain / times are drawn from the tables most of the time, sometimes
** unsupported, to cover the error paths. */
#include <stdlib.h>
#include "gts_gen.h"

struct model_res { int ret0; int new_gain; int computed; };

static struct model_res model_new_gain (const struct gts_cfg * c, u64 max, int old_gain,
                                        int old_ti, int new_ti)
{
  struct model_res r = { 0, -1, 0 };
  u64 total, scale, q, unk;
  if (new_ti < 0 || old_ti < 0 || gts_model_gain_idx (c, old_gain) < 0) return r;
  total = (u64)old_gain * (u64)c->t[old_ti].mul;
  scale = max / total;
  if (scale == 0 || scale > max) return r;
  q = max / scale;
  unk = q / (u64)c->t[new_ti].mul;
  r.computed = 1;
  r.new_gain = (int)unk;
  r.ret0 = unk != 0 && unk * (u64)c->t[new_ti].mul == q && gts_model_gain_idx (c, (long long)unk) >= 0;
  return r;
}

static int model_closest_low (const struct gts_cfg * c, int x, bool * in_range)
{
  int best = -1, bigger = 0;
  for (int i = 0; i < c->ng; i++) {
    if (c->g[i].gain == x) { *in_range = true; return x; }
    if (c->g[i].gain < x && (best < 0 || c->g[i].gain > best)) best = c->g[i].gain;
    if (c->g[i].gain > x) bigger = 1;
  }
  *in_range = best >= 0 && bigger;
  return best;
}

static int model_min_gain (const struct gts_cfg * c)
{
  int m = c->g[0].gain;
  for (int i = 1; i < c->ng; i++) if (c->g[i].gain < m) m = c->g[i].gain;
  return m;
}

static void test_new_gain (hegel_testcase * tc)
{
  struct gts_cfg * c = hegel_alloc (tc, sizeof *c);
  struct iio_gts gts;
  int old_gain, old_ti, new_ti, old_time, new_time, ret, ng;
  bool in_range;
  struct model_res m;
  u64 max;
  char note[160];

  gts_gen_cfg (tc, c, 1, GTS_MAXG, 1, GTS_MAXT);
  max = gts_model_max (c);
  old_gain = hegel_draw_int (tc, 0, 9) ? c->g[hegel_draw_int (tc, 0, c->ng - 1)].gain
                                       : hegel_draw_int (tc, -2, 70000);
  if (hegel_draw_int (tc, 0, 9)) {
    old_ti = hegel_draw_int (tc, 0, c->nt - 1);
    old_time = c->t[old_ti].time_us;
  } else {
    old_time = hegel_draw_int (tc, -1, 3000000);
    old_ti = gts_model_time_idx_by_time (c, old_time);
  }
  if (hegel_draw_int (tc, 0, 9)) {
    new_ti = hegel_draw_int (tc, 0, c->nt - 1);
    new_time = c->t[new_ti].time_us;
  } else {
    new_time = hegel_draw_int (tc, -1, 3000000);
    new_ti = gts_model_time_idx_by_time (c, new_time);
  }
  gts_note_cfg (tc, c);
  snprintf (note, sizeof note, "old_gain %d old_time %d new_time %d", old_gain, old_time, new_time);
  hegel_note (tc, note);

  ret = gts_init (c, &gts);
  HEGEL_ASSERT (ret == 0, "init of a valid configuration failed: %d", ret);
  m = model_new_gain (c, max, old_gain, old_ti, new_ti);

  /* by time */
  ng = -777;
  ret = iio_gts_find_new_gain_by_old_gain_time (&gts, old_gain, old_time, new_time, &ng);
  HEGEL_ASSERT (ret == 0 || ret == -EINVAL, "by_old_gain_time returned %d", ret);
  HEGEL_ASSERT ((ret == 0) == m.ret0, "by_old_gain_time ret %d new_gain %d, model %s (gain %d)",
                ret, ng, m.ret0 ? "succeeds" : "fails", m.new_gain);
  HEGEL_ASSERT (ng == m.new_gain, "by_old_gain_time new_gain %d, model %d (computed %d)",
                ng, m.new_gain, m.computed);

  /* by selector (only meaningful when both times are in the table) */
  if (old_ti >= 0 && new_ti >= 0) {
    ng = -777;
    ret = iio_gts_find_new_gain_sel_by_old_gain_time (&gts, old_gain, c->t[old_ti].sel,
                                                      c->t[new_ti].sel, &ng);
    HEGEL_ASSERT ((ret == 0) == m.ret0 && ng == m.new_gain,
                  "by_sel: ret %d new_gain %d, model ret0=%d gain %d", ret, ng, m.ret0, m.new_gain);
  }

  /* _min variant */
  ng = -777;
  in_range = false;
  ret = iio_gts_find_new_gain_by_gain_time_min (&gts, old_gain, old_time, new_time, &ng, &in_range);
  if (!m.computed || m.new_gain < 0) {
    HEGEL_ASSERT (ret == -EINVAL, "_min: nothing computable, got ret %d gain %d", ret, ng);
  } else if (m.ret0) {
    HEGEL_ASSERT (ret == 0 && ng == m.new_gain && in_range,
                  "_min exact: ret %d gain %d in_range %d, want %d", ret, ng, in_range, m.new_gain);
  } else {
    bool mr;
    int low = model_closest_low (c, m.new_gain, &mr);
    int want = low >= 0 ? low : model_min_gain (c);
    if (low < 0) mr = false;
    HEGEL_ASSERT (ret == 0, "_min: computable gain %d but ret %d", m.new_gain, ret);
    HEGEL_ASSERT (ng == want && in_range == mr,
                  "_min: ideal %d -> gain %d in_range %d, model %d in_range %d",
                  m.new_gain, ng, in_range, want, mr);
    HEGEL_ASSERT (gts_model_gain_idx (c, ng) >= 0, "_min returned unsupported gain %d", ng);
  }
  iio_gts_purge_avail_tables (&gts);
}

int main (void)
{
  hegel_run_test_n (test_new_gain, 2000);
  return 0;
}
