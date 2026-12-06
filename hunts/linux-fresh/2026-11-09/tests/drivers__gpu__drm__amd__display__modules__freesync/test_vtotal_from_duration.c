/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* calc_v_total_from_duration (the BTR frame-insertion v_total): the
** duration is clamped to [min_duration_in_us, max_duration_in_us], then
**   - HDMI: v_total = ceil(d * pix_clk_100hz / (h_total * 10000)) ("ceiling
**     for MMax and MMin for MVRR");
**   - other signals: floor(d * pix_clk_100hz / (h_total * 10000));
** never below the nominal v_total.  Checked exactly against 128-bit
** arithmetic.  The non-HDMI path multiplies by pix_clk_100hz / 10, which is
** exact only for pixel clocks that are a multiple of 1 kHz: that case and
** HDMI are expected green; a pixel clock with a nonzero 100 Hz digit is
** checked by a separate assertion, expected red? (a line or two short). */
#include "fs_harness.h"

static void test_vtotal_from_duration (hegel_testcase *tc)
{
  fs_reset ();
  struct fs_env e;
  bool m10;
  fs_env_init (tc, &e, &m10);
  struct dc_crtc_timing *t = &e.stream.timing;
  struct mod_vrr_params vrr;
  memset (&vrr, 0, sizeof vrr);
  vrr.min_duration_in_us = (uint32_t) hegel_draw_int (tc, 1000, 50000);
  vrr.max_duration_in_us = (uint32_t) hegel_draw_int (tc, (int) vrr.min_duration_in_us, 1000000);
  unsigned d = (unsigned) hegel_draw_int (tc, 0, 2000000);
  fs_note_timing (tc, &e);
  unsigned v = calc_v_total_from_duration (&e.stream, &vrr, d);
  uint64_t dc = d < vrr.min_duration_in_us ? vrr.min_duration_in_us
              : d > vrr.max_duration_in_us ? vrr.max_duration_in_us : d;
  u128 num = (u128) dc * t->pix_clk_100hz, den = (u128) t->h_total * 10000u;
  bool hdmi = dc_is_hdmi_signal (e.stream.signal);
  uint64_t exact = (uint64_t) (hdmi ? (num + den - 1) / den : num / den);
  uint64_t want = exact > t->v_total ? exact : t->v_total;
  char msg[128];
  snprintf (msg, sizeof msg, "duration %u (clamped %llu) us, hdmi %d, pix%%10 %u: v_total %u, want %llu",
            d, (unsigned long long) dc, hdmi, t->pix_clk_100hz % 10, v, (unsigned long long) want);
  hegel_note (tc, msg);
  if (hdmi || t->pix_clk_100hz % 10 == 0)
    HEGEL_ASSERT (v == want, "v_total %u, exact %llu", v, (unsigned long long) want);
  else
    HEGEL_ASSERT (v == want, "non-HDMI, pixel clock %u (100 Hz digit dropped): v_total %u, exact %llu",
                  t->pix_clk_100hz, v, (unsigned long long) want);
  HEGEL_ASSERT (fs_assert_count == 0, "%s", fs_assert_last);
}

int main (void)
{
  hegel_run_test_n (test_vtotal_from_duration, 1000);
  return 0;
}
