/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* mod_freesync_build_vrr_params on a fresh mod_vrr_params, against a model
** of its range computation and its invariants:
**   - UNSUPPORTED: not supported, v_total_min == v_total_max == nominal;
**   - otherwise: max = min(config max, nominal field rate); min =
**     max(config min, the hardware minimum pix*1e8/(h_total*max_hw_v_total)),
**     capped at max; the "config max == 2 * config min == rounded nominal"
**     rule makes min = nominal / 2; durations are 1e12 / refresh; BTR is
**     enabled iff configured and max >= 2 * min; the BTR mid point is the
**     mean of the durations; ACTIVE_VARIABLE with a range under
**     MIN_REFRESH_RANGE (10 Hz) falls back to INACTIVE;
**   - always: nominal <= v_total_min <= v_total_max, allow_otg_v_count_halt
**     iff ACTIVE_FIXED, send_info_frame == vsif_supported, no ASSERT;
**   - ACTIVE_VARIABLE: v_total_max never exceeds the hardware max v_total
**     (what the min clamp is for).
** Expected green.  A separate assertion checks the same hardware bound for
** ACTIVE_FIXED, whose fixed refresh is not clamped to the hardware minimum:
** expected red? when the configured fixed rate is below it. */
#include "fs_harness.h"

static void test_build_vrr_params (hegel_testcase *tc)
{
  fs_reset ();
  struct fs_env e;
  fs_env_init (tc, &e, NULL);
  struct dc_crtc_timing *t = &e.stream.timing;
  struct mod_freesync_config c;
  fs_draw_config (tc, &e, &c, hegel_draw_int (tc, 0, 4));
  t->min_refresh_in_uhz = c.min_refresh_in_uhz;
  t->max_refresh_in_uhz = c.max_refresh_in_uhz;
  fs_note_timing (tc, &e);
  fs_note_config (tc, &c);
  struct mod_vrr_params v;
  memset (&v, 0, sizeof v);
  mod_freesync_build_vrr_params (e.mod, &e.stream, &c, &v);
  fs_note_vrr (tc, "after build", &v);

  HEGEL_ASSERT (fs_assert_count == 0, "%s", fs_assert_last);
  if (c.state == VRR_STATE_UNSUPPORTED) {
    HEGEL_ASSERT (!v.supported && v.state == VRR_STATE_UNSUPPORTED, "unsupported config");
    HEGEL_ASSERT (v.adjust.v_total_min == t->v_total && v.adjust.v_total_max == t->v_total,
                  "unsupported: v_total [%u, %u], nominal %u", v.adjust.v_total_min,
                  v.adjust.v_total_max, t->v_total);
    return;
  }
  uint64_t nom = fs_nominal_uhz (t);
  uint64_t maxhw = 0, minhw = 0;
  if (e.dc.caps.max_v_total) {
    maxhw = e.dc.caps.max_v_total;
    if (e.dc.caps.vtotal_limited_by_fp2) maxhw -= t->v_front_porch + 1;
    minhw = (uint64_t) ((u128) t->pix_clk_100hz * 100000000u / ((u128) t->h_total * maxhw));
  }
  uint64_t mn = minhw > c.min_refresh_in_uhz ? minhw : c.min_refresh_in_uhz;
  uint64_t mx = c.max_refresh_in_uhz < nom ? c.max_refresh_in_uhz : nom;
  if (mn > mx) mn = mx;
  uint64_t rounded = (nom + 50000) / 100000 * 100000;
  if ((uint64_t) c.max_refresh_in_uhz == 2ull * c.min_refresh_in_uhz && c.max_refresh_in_uhz == rounded)
    mn = nom / 2;
  HEGEL_ASSERT (v.supported, "supported config not supported");
  HEGEL_ASSERT (v.min_refresh_in_uhz == mn && v.max_refresh_in_uhz == mx,
                "range [%u, %u] uHz, model [%llu, %llu]", v.min_refresh_in_uhz, v.max_refresh_in_uhz,
                (unsigned long long) mn, (unsigned long long) mx);
  HEGEL_ASSERT (v.max_duration_in_us == 1000000000000ull / mn &&
                v.min_duration_in_us == 1000000000000ull / mx,
                "durations [%u, %u] us", v.min_duration_in_us, v.max_duration_in_us);
  HEGEL_ASSERT (v.btr.btr_enabled == (c.btr && !(mx < 2 * mn)), "btr_enabled %d", v.btr.btr_enabled);
  HEGEL_ASSERT (v.btr.mid_point_in_us == (v.min_duration_in_us + v.max_duration_in_us) / 2,
                "mid point %u", v.btr.mid_point_in_us);
  HEGEL_ASSERT (v.send_info_frame == c.vsif_supported, "send_info_frame");
  HEGEL_ASSERT (!!v.adjust.allow_otg_v_count_halt == (c.state == VRR_STATE_ACTIVE_FIXED),
                "allow_otg_v_count_halt %u", v.adjust.allow_otg_v_count_halt);
  uint64_t range = (mx + 500000) / 1000000 - (mn + 500000) / 1000000;
  if (c.state == VRR_STATE_ACTIVE_VARIABLE && range < 10)
    HEGEL_ASSERT (v.state == VRR_STATE_INACTIVE, "narrow range %llu Hz kept state %d",
                  (unsigned long long) range, v.state);
  HEGEL_ASSERT (t->v_total <= v.adjust.v_total_min && v.adjust.v_total_min <= v.adjust.v_total_max,
                "v_total [%u, %u], nominal %u", v.adjust.v_total_min, v.adjust.v_total_max, t->v_total);
  if (maxhw && maxhw >= t->v_total && v.state == VRR_STATE_ACTIVE_VARIABLE)
    HEGEL_ASSERT (v.adjust.v_total_max <= maxhw, "v_total_max %u above the hardware max %llu",
                  v.adjust.v_total_max, (unsigned long long) maxhw);
  if (maxhw && maxhw >= t->v_total && v.state == VRR_STATE_ACTIVE_FIXED)
    HEGEL_ASSERT (v.adjust.v_total_max <= maxhw,
                  "fixed %u uHz: v_total %u above the hardware max %llu (hw min refresh %llu)",
                  c.fixed_refresh_in_uhz, v.adjust.v_total_max, (unsigned long long) maxhw,
                  (unsigned long long) minhw);
}

int main (void)
{
  hegel_run_test_n (test_build_vrr_params, 2000);
  return 0;
}
