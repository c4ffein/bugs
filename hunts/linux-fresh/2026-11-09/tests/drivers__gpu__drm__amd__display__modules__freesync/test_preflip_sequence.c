/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* A FreeSync session: build ACTIVE_VARIABLE params (BTR on or off), then a
** drawn sequence of flips (mod_freesync_handle_preflip with render times
** below, inside, above and far above the VRR window) and vblanks
** (mod_freesync_handle_v_update), checking after every step:
**   - nominal v_total <= v_total_min <= v_total_max;
**   - BTR (below the range, apply_below_the_range): while active with frames
**     to insert, each inserted frame lasts between min_duration_in_us and
**     max_duration_in_us -- inserting frames is what keeps every frame inside
**     the panel's window -- and frame_counter <= frames_to_insert; never
**     active when not enabled;
**   - fixed refresh (apply_fixed_refresh, the non-BTR path) only without BTR,
**     and while fixed, v_total_min == v_total_max;
**   - no ASSERT.
** Expected green (the inserted-duration bound is the one to watch). */
#include "fs_harness.h"

static void check (hegel_testcase *tc, const struct fs_env *e, const struct mod_vrr_params *v,
                   int step)
{
  const struct dc_crtc_timing *t = &e->stream.timing;
  HEGEL_ASSERT (fs_assert_count == 0, "step %d: %s", step, fs_assert_last);
  HEGEL_ASSERT (t->v_total <= v->adjust.v_total_min && v->adjust.v_total_min <= v->adjust.v_total_max,
                "step %d: v_total [%u, %u], nominal %u", step, v->adjust.v_total_min,
                v->adjust.v_total_max, t->v_total);
  if (!v->btr.btr_enabled)
    HEGEL_ASSERT (!v->btr.btr_active, "step %d: BTR active but not enabled", step);
  if (v->btr.btr_active && v->btr.frames_to_insert > 0) {
    HEGEL_ASSERT (v->btr.inserted_duration_in_us >= v->min_duration_in_us &&
                  v->btr.inserted_duration_in_us <= v->max_duration_in_us,
                  "step %d: inserted frame %u us outside [%u, %u]", step,
                  v->btr.inserted_duration_in_us, v->min_duration_in_us, v->max_duration_in_us);
    HEGEL_ASSERT (v->btr.frame_counter <= v->btr.frames_to_insert, "step %d: counter %u > %u", step,
                  v->btr.frame_counter, v->btr.frames_to_insert);
  }
  if (v->fixed.fixed_active) {
    HEGEL_ASSERT (!v->btr.btr_enabled, "step %d: fixed refresh with BTR enabled", step);
    HEGEL_ASSERT (v->adjust.v_total_min == v->adjust.v_total_max, "step %d: fixed but [%u, %u]",
                  step, v->adjust.v_total_min, v->adjust.v_total_max);
  }
}

static void test_preflip_sequence (hegel_testcase *tc)
{
  fs_reset ();
  struct fs_env e;
  fs_env_init (tc, &e, NULL);
  struct dc_crtc_timing *t = &e.stream.timing;
  uint64_t nom = fs_nominal_uhz (t);
  struct mod_freesync_config c;
  memset (&c, 0, sizeof c);
  c.state = VRR_STATE_ACTIVE_VARIABLE;
  c.btr = hegel_draw_int (tc, 0, 3) != 0;
  c.vsif_supported = true;
  c.min_refresh_in_uhz = (unsigned) hegel_draw_u64 (tc, 1000000, nom / 2);
  c.max_refresh_in_uhz = (unsigned) hegel_draw_u64 (tc, c.min_refresh_in_uhz + 10000000 < nom
                                                       ? c.min_refresh_in_uhz + 10000000 : nom, nom);
  t->min_refresh_in_uhz = c.min_refresh_in_uhz;
  t->max_refresh_in_uhz = c.max_refresh_in_uhz;
  fs_note_timing (tc, &e);
  fs_note_config (tc, &c);
  struct mod_vrr_params v;
  memset (&v, 0, sizeof v);
  mod_freesync_build_vrr_params (e.mod, &e.stream, &c, &v);
  fs_note_vrr (tc, "built", &v);
  hegel_assume (tc, v.supported && v.state == VRR_STATE_ACTIVE_VARIABLE);
  check (tc, &e, &v, 0);

  unsigned now = (unsigned) hegel_draw_int (tc, 0, 1000000);
  e.plane.time.prev_update_time_in_us = now;
  int steps = hegel_draw_int (tc, 1, 40);
  char msg[96];
  for (int s = 1; s <= steps; s++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (hegel_draw_int (tc, 0, 2) != 0) {
      unsigned lo = v.min_duration_in_us, hi = v.max_duration_in_us, r;
      switch (hegel_draw_int (tc, 0, 3)) {
      case 0: r = (unsigned) hegel_draw_int (tc, 1, (int) lo); break;
      case 1: r = (unsigned) hegel_draw_int (tc, (int) lo, (int) hi); break;
      case 2: r = (unsigned) hegel_draw_int (tc, (int) hi, (int) hi * 3); break;
      default: r = (unsigned) hegel_draw_int (tc, (int) hi * 3, 5000000); break;
      }
      now += r;
      snprintf (msg, sizeof msg, "step %d: flip after %u us", s, r);
      hegel_note (tc, msg);
      mod_freesync_handle_preflip (e.mod, &e.plane, &e.stream, now, &v);
      e.plane.time.prev_update_time_in_us = now;
    } else {
      unsigned dt = (unsigned) hegel_draw_int (tc, 1, (int) v.max_duration_in_us);
      now += dt;
      fs_clock_ns = (unsigned long long) now * 1000;
      snprintf (msg, sizeof msg, "step %d: vblank after %u us", s, dt);
      hegel_note (tc, msg);
      mod_freesync_handle_v_update (e.mod, &e.stream, &v);
    }
    hegel_stop_span (tc, 0);
    fs_note_vrr (tc, "now", &v);
    check (tc, &e, &v, s);
  }
}

int main (void)
{
  hegel_run_test_n (test_preflip_sequence, 1000);
  return 0;
}
