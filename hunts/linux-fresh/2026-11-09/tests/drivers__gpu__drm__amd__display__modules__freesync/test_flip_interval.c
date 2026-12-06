/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* The flip-interval workaround (determine_flip_interval_workaround_req,
** driven through mod_freesync_handle_v_update / _handle_preflip): a flip
** that comes after >= 2 vblanks and less than 500 us after the last one is
** an "instance"; per the comment in the code, "Start workaround if we detect
** 5 consecutive instances of the above case", and a flip that is not an
** instance resets the count.  Property, against that model: after a drawn
** sequence of flips (instances or not), flip_interval_workaround_active is
** set exactly when some run of consecutive instances reached 5.  The code
** tests counter > FREESYNC_CONSEC_FLIP_AFTER_VSYNC (5), i.e. starts on the
** 6th: expected red? (comment and code disagree by one; which one is meant
** is for the maintainers). */
#include "fs_harness.h"

static void test_flip_interval (hegel_testcase *tc)
{
  fs_reset ();
  struct fs_env e;
  fs_env_init (tc, &e, NULL);
  struct dc_crtc_timing *t = &e.stream.timing;
  uint64_t nom = fs_nominal_uhz (t);
  struct mod_freesync_config c;
  memset (&c, 0, sizeof c);
  c.state = VRR_STATE_ACTIVE_VARIABLE;
  c.btr = HEGEL_DRAW_BOOL ();
  c.min_refresh_in_uhz = (unsigned) (nom / 3 > 1000000 ? nom / 3 : 1000000);
  c.max_refresh_in_uhz = (unsigned) nom;
  t->min_refresh_in_uhz = c.min_refresh_in_uhz;
  t->max_refresh_in_uhz = c.max_refresh_in_uhz;
  struct mod_vrr_params v;
  memset (&v, 0, sizeof v);
  mod_freesync_build_vrr_params (e.mod, &e.stream, &c, &v);
  hegel_assume (tc, v.supported && v.state == VRR_STATE_ACTIVE_VARIABLE);

  unsigned now = 1000000;
  e.plane.time.prev_update_time_in_us = now;
  int run = 0;
  bool reached = false;
  int flips = hegel_draw_int (tc, 1, 9);
  char msg[96];
  for (int f = 0; f < flips && !reached; f++) {
    bool inst = hegel_draw_int (tc, 0, 3) != 0;
    int vblanks = inst ? hegel_draw_int (tc, 2, 3) : hegel_draw_int (tc, 0, 3);
    unsigned delay = inst ? (unsigned) hegel_draw_int (tc, 0, 499)
                          : (unsigned) hegel_draw_int (tc, 0, 2000);
    if (vblanks < 2 || delay >= 500) inst = false;
    for (int b = 0; b < vblanks; b++) {
      now += 16000;
      fs_clock_ns = (unsigned long long) now * 1000;
      mod_freesync_handle_v_update (e.mod, &e.stream, &v);
    }
    now += delay;
    mod_freesync_handle_preflip (e.mod, &e.plane, &e.stream, now, &v);
    e.plane.time.prev_update_time_in_us = now;
    run = inst ? run + 1 : 0;
    if (run >= 5) reached = true;
    snprintf (msg, sizeof msg, "flip %d: %d vblanks, %u us after the last: instance %d, run %d -> "
              "active %d counter %u", f, vblanks, delay, inst, run,
              v.flip_interval.flip_interval_workaround_active,
              v.flip_interval.flip_interval_detect_counter);
    hegel_note (tc, msg);
    /* before 5, and at the 5th instance, the state must agree with the model */
    HEGEL_ASSERT (v.flip_interval.flip_interval_workaround_active == reached,
                  "after flip %d (run of %d instances) workaround active %d, model %d", f, run,
                  v.flip_interval.flip_interval_workaround_active, reached);
  }
  HEGEL_ASSERT (fs_assert_count == 0, "%s", fs_assert_last);
}

int main (void)
{
  hegel_run_test_n (test_flip_interval, 1000);
  return 0;
}
