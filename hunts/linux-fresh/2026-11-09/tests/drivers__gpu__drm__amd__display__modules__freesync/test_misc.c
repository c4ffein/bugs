/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Small contracts of the module's API:
**   - mod_freesync_create(NULL) is NULL; with a dc it is non-NULL and
**     mod_freesync_destroy takes it (and NULL);
**   - mod_freesync_get_freesync_enabled is true iff the state is neither
**     UNSUPPORTED nor DISABLED ("supported and enabled (even if inactive)");
**   - build_vrr_params / handle_preflip / handle_v_update with a NULL module
**     leave the params untouched, and handle_preflip / handle_v_update leave
**     unsupported params untouched;
**   - mod_freesync_calc_nominal_field_rate is pix_clk * 1e8 / (h * v) uHz,
**     truncated (what build_vrr_params' range model assumes).
** Expected green. */
#include "fs_harness.h"

static void test_misc (hegel_testcase *tc)
{
  fs_reset ();
  struct fs_env e;
  fs_env_init (tc, &e, NULL);
  HEGEL_ASSERT (mod_freesync_create (NULL) == NULL, "create(NULL) returned a module");
  HEGEL_ASSERT (e.mod != NULL, "create(dc) failed");
  mod_freesync_destroy (NULL);

  struct mod_vrr_params v, w;
  memset (&v, 0, sizeof v);
  v.state = (enum mod_vrr_state) hegel_draw_int (tc, 0, 4);
  bool en = mod_freesync_get_freesync_enabled (&v);
  HEGEL_ASSERT (en == (v.state != VRR_STATE_UNSUPPORTED && v.state != VRR_STATE_DISABLED),
                "state %d: enabled %d", v.state, en);

  memset (&v, 0, sizeof v);
  v.min_refresh_in_uhz = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
  v.max_refresh_in_uhz = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
  v.adjust.v_total_min = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
  v.adjust.v_total_max = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
  v.btr.frames_to_insert = (uint32_t) hegel_draw_int (tc, 0, 10);
  v.btr.mid_point_in_us = (uint32_t) hegel_draw_int (tc, 1, 100000);
  v.supported = HEGEL_DRAW_BOOL ();
  v.state = (enum mod_vrr_state) hegel_draw_int (tc, 0, 4);
  v.btr.btr_enabled = HEGEL_DRAW_BOOL ();
  v.btr.btr_active = HEGEL_DRAW_BOOL ();
  v.fixed.fixed_active = HEGEL_DRAW_BOOL ();
  v.fixed.ramping_active = HEGEL_DRAW_BOOL ();
  memcpy (&w, &v, sizeof v);
  struct mod_freesync_config c;
  fs_draw_config (tc, &e, &c, hegel_draw_int (tc, 0, 4));
  mod_freesync_build_vrr_params (NULL, &e.stream, &c, &v);
  mod_freesync_handle_preflip (NULL, &e.plane, &e.stream, 12345, &v);
  mod_freesync_handle_v_update (NULL, &e.stream, &v);
  HEGEL_ASSERT (memcmp (&v, &w, sizeof v) == 0, "a NULL module changed the params");
  if (!v.supported) {
    mod_freesync_handle_preflip (e.mod, &e.plane, &e.stream, 12345, &v);
    mod_freesync_handle_v_update (e.mod, &e.stream, &v);
    HEGEL_ASSERT (memcmp (&v, &w, sizeof v) == 0, "unsupported params changed");
  }
  uint64_t nom = mod_freesync_calc_nominal_field_rate (&e.stream);
  HEGEL_ASSERT (nom == fs_nominal_uhz (&e.stream.timing), "nominal %llu, model %llu",
                (unsigned long long) nom, (unsigned long long) fs_nominal_uhz (&e.stream.timing));
  mod_freesync_destroy (e.mod);
}

int main (void)
{
  hegel_run_test_n (test_misc, 500);
  return 0;
}
