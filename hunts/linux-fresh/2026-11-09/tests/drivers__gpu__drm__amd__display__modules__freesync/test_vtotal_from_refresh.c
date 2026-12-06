/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* mod_freesync_calc_v_total_from_refresh, the other regimes:
**   - refresh 0: the nominal v_total;
**   - at the panel's minimum (refresh <= timing.min_refresh_in_uhz): rounded
**     DOWN ("to avoid stretching vblank over panel's vtotal boundary"): the
**     refresh of the result is >= the target (v <= floor(v*)) unless clamped
**     to the nominal v_total, and it is within one line of
**     max(nominal, floor(v*));
**   - in between: rounded to nearest, within one line of v*, never below
**     the nominal v_total;
** no ASSERT fires.  Expected green (the truncations only lower v). */
#include "fs_harness.h"

static void test_vtotal_from_refresh (hegel_testcase *tc)
{
  fs_reset ();
  struct fs_env e;
  bool m10;
  fs_env_init (tc, &e, &m10);
  struct dc_crtc_timing *t = &e.stream.timing;
  uint64_t nom = fs_nominal_uhz (t);
  uint64_t lo_b = nom / 4 + 1, hi_b = nom + nom / 8 + 1;
  t->min_refresh_in_uhz = (uint32_t) hegel_draw_u64 (tc, lo_b, nom);
  t->max_refresh_in_uhz = (uint32_t) hegel_draw_u64 (tc, t->min_refresh_in_uhz + 2, hi_b + 2);
  int regime = hegel_draw_int (tc, 0, 2);
  uint64_t r;
  if (regime == 0) r = 0;
  else if (regime == 1) r = hegel_draw_u64 (tc, lo_b > 1000000 ? lo_b : 1000000, t->min_refresh_in_uhz);
  else r = hegel_draw_u64 (tc, t->min_refresh_in_uhz + 1, t->max_refresh_in_uhz - 1);
  hegel_assume (tc, regime == 0 || r >= 1000000);
  fs_note_timing (tc, &e);
  unsigned v = mod_freesync_calc_v_total_from_refresh (&e.stream, (unsigned) r);
  char msg[128];
  snprintf (msg, sizeof msg, "regime %d target %llu uHz (min %u max %u): v_total %u", regime,
            (unsigned long long) r, t->min_refresh_in_uhz, t->max_refresh_in_uhz, v);
  hegel_note (tc, msg);
  HEGEL_ASSERT (v >= t->v_total, "v_total %u below nominal %u", v, t->v_total);
  if (regime == 0) {
    HEGEL_ASSERT (v == t->v_total, "refresh 0 gave %u, not the nominal %u", v, t->v_total);
  } else if (regime == 1) {
    uint64_t fl = fs_lines_floor (t, r);
    uint64_t want = fl > t->v_total ? fl : t->v_total;
    HEGEL_ASSERT (v == t->v_total || fs_cmp_refresh (t, v, r) >= 0,
                  "rounded-down v_total %u gives a refresh below the %llu uHz minimum", v,
                  (unsigned long long) r);
    HEGEL_ASSERT (v + 1 >= want && v <= want, "v_total %u, want %llu (within one line below)", v,
                  (unsigned long long) want);
  } else {
    uint64_t fl = fs_lines_floor (t, r), ce = fs_lines_ceil (t, r);
    if (ce <= t->v_total) {
      HEGEL_ASSERT (v == t->v_total, "clamped case: %u, nominal %u", v, t->v_total);
    } else {
      HEGEL_ASSERT (v + 1 >= fl && v <= ce + 1, "nearest v_total %u, exact in [%llu, %llu]", v,
                    (unsigned long long) fl, (unsigned long long) ce);
    }
  }
  HEGEL_ASSERT (fs_assert_count == 0, "%s", fs_assert_last);
}

int main (void)
{
  hegel_run_test_n (test_vtotal_from_refresh, 1000);
  return 0;
}
