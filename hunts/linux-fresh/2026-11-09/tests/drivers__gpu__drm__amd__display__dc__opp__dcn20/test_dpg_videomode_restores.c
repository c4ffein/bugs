/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Round trip: test pattern on, then back to video mode.  With
** disable_dyn_exp_for_test_pattern set, opp2_set_disp_pattern_generator
** turns FMT_DYNAMIC_EXP_EN off for a 12-bpc test pattern and, on
** CONTROLLER_DP_TEST_PATTERN_VIDEOMODE, turns it ON unconditionally.  The
** dynamic expansion setting belongs to opp1_set_dyn_expansion (off for
** 6 bpc, for non-HDMI/DP signals, and when opp->dyn_expansion is DISABLE);
** leaving a test pattern must give back the FMT_DYNAMIC_EXP_CNTL the stream
** had before it.  Property: after pattern P then VIDEOMODE, the whole
** FMT_DYNAMIC_EXP_CNTL register equals its value before P.
** (No in-tree code sets dc->debug.disable_dynamic_expansion_for_test_pattern
** today, so this guards a debug option; with the flag off the register must
** not be touched at all.) */
#include "opp_harness.h"

static void test_restore (hegel_testcase *tc)
{
  struct output_pixel_processor *opp = h_setup (&h_regs_dcn20);
  h_draw_regfile (tc);
  /* the state opp1_set_dyn_expansion leaves: EN/MODE in {0,1} */
  H_PUT (FMT_DYNAMIC_EXP_CNTL, FMT_DYNAMIC_EXP_EN, hegel_draw_int (tc, 0, 1));
  H_PUT (FMT_DYNAMIC_EXP_CNTL, FMT_DYNAMIC_EXP_MODE, hegel_draw_int (tc, 0, 1));
  enum controller_dp_test_pattern p = h_draw_pattern (tc);
  enum controller_dp_color_space cs = h_draw_cspace (tc);
  enum dc_color_depth d = h_draw_depth (tc);
  bool flag = hegel_draw_bool (tc);
  struct tg_color c = h_draw_color10 (tc);
  uint32_t exp_before = fake_mmio[H_ADDR (FMT_DYNAMIC_EXP_CNTL)];
  char note[128];
  snprintf (note, sizeof note, "pattern=%d depth=%d flag=%d FMT_DYNAMIC_EXP_CNTL=0x%x",
            p, d, flag, exp_before);
  hegel_note (tc, note);

  opp->funcs->opp_set_disp_pattern_generator (opp, p, cs, d, &c, 640, 480, 0, flag);
  if (!flag)
    HEGEL_ASSERT (fake_mmio[H_ADDR (FMT_DYNAMIC_EXP_CNTL)] == exp_before,
                  "dyn exp changed with the flag off");
  opp->funcs->opp_set_disp_pattern_generator (opp, CONTROLLER_DP_TEST_PATTERN_VIDEOMODE,
                                              cs, d, &c, 640, 480, 0, flag);
  H_ASSERT_CLEAN ("pattern round trip");
  HEGEL_ASSERT (fake_mmio[H_ADDR (FMT_DYNAMIC_EXP_CNTL)] == exp_before,
                "FMT_DYNAMIC_EXP_CNTL 0x%x before pattern %d, 0x%x after returning to video",
                exp_before, p, fake_mmio[H_ADDR (FMT_DYNAMIC_EXP_CNTL)]);
  HEGEL_ASSERT (H_GET (DPG_CONTROL, DPG_EN) == 0, "DPG still enabled in video mode");
}

int main (void)
{
  hegel_run_test_n (test_restore, 500);
  return 0;
}
