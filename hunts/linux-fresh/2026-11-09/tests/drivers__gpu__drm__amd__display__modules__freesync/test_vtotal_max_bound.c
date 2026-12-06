/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* mod_freesync_calc_v_total_from_refresh at the panel's MAXIMUM refresh
** (refresh >= stream->timing.max_refresh_in_uhz).  Its comment: "round up
** the vtotal value to prevent off-by-one error causing v_total_min to be
** below the panel's lower bound".  Property: the returned v_total is at
** least ceil(v*) with v* = pix_clk * 1e8 / (h_total * refresh) the exact
** line count -- i.e. the refresh of the programmed v_total never exceeds the
** target -- and at most max(nominal v_total, ceil(v*)).  The code rounds up
** only after truncating the frame duration to whole ns and the quotient by
** h_total, so a target whose exact line count is a hair above an integer
** (drawn on purpose half the time: r = floor(refresh of N lines)) comes out
** one line short: expected red? (the overshoot is below 1 uHz). */
#include "fs_harness.h"

static void test_vtotal_max_bound (hegel_testcase *tc)
{
  fs_reset ();
  struct fs_env e;
  bool m10;
  fs_env_init (tc, &e, &m10);
  struct dc_crtc_timing *t = &e.stream.timing;
  uint64_t nom = fs_nominal_uhz (t);
  uint64_t r;
  if (HEGEL_DRAW_BOOL ()) {
    uint64_t n = (uint64_t) hegel_draw_int (tc, (int) t->v_total, (int) t->v_total * 4);
    r = (uint64_t) ((u128) t->pix_clk_100hz * 100000000u / ((u128) t->h_total * n));
  } else {
    r = hegel_draw_u64 (tc, nom / 4 + 1, nom + nom / 8 + 1);
  }
  hegel_assume (tc, r >= 1000000 && r <= UINT32_MAX);
  t->max_refresh_in_uhz = (uint32_t) r;
  t->min_refresh_in_uhz = (uint32_t) (r / 2);
  fs_note_timing (tc, &e);
  uint64_t lo = fs_lines_ceil (t, r);
  uint64_t want = lo > t->v_total ? lo : t->v_total;
  unsigned v = mod_freesync_calc_v_total_from_refresh (&e.stream, (unsigned) r);
  char msg[160];
  snprintf (msg, sizeof msg, "target %llu uHz: v_total %u, exact ceil %llu, expected %llu",
            (unsigned long long) r, v, (unsigned long long) lo, (unsigned long long) want);
  hegel_note (tc, msg);
  HEGEL_ASSERT (v >= lo, "v_total %u below ceil(v*) = %llu: its refresh exceeds the %llu uHz max",
                v, (unsigned long long) lo, (unsigned long long) r);
  HEGEL_ASSERT (v <= want, "v_total %u above max(nominal, ceil(v*)) = %llu", v,
                (unsigned long long) want);
  HEGEL_ASSERT (fs_assert_count == 0, "%s", fs_assert_last);
}

int main (void)
{
  hegel_run_test_n (test_vtotal_max_bound, 2000);
  return 0;
}
