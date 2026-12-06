/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract of dpg_is_blanked as its caller uses it.  dcn20_hwseq.c
** (dcn20_blank_pixel_data path, "don't override the blank pattern if
** already enabled with the correct one") returns early when
** opp->funcs->dpg_is_blanked() is true, so a true answer must mean the DPG
** shows the blank pattern: the solid-colour one (HORIZONTALBARS with both
** colour slots equal).  opp2_dpg_is_blanked reads DPG_MODE but only checks
** DPG_EN and the pending bit, so any enabled test pattern (colour squares,
** bars, ramp) reads as "blanked".
**
** Sequence: program a drawn test pattern, let the double buffer latch
** (pending = 0), ask dpg_is_blanked. */
#include "opp_harness.h"

static bool shows_solid_colour (void)
{
  return H_GET (DPG_CONTROL, DPG_EN) == 1 &&
         H_GET (DPG_CONTROL, DPG_MODE) == TEST_PATTERN_MODE_HORIZONTALBARS &&
         H_GET (DPG_COLOUR_R_CR, DPG_COLOUR0_R_CR) == H_GET (DPG_COLOUR_R_CR, DPG_COLOUR1_R_CR) &&
         H_GET (DPG_COLOUR_G_Y, DPG_COLOUR0_G_Y) == H_GET (DPG_COLOUR_G_Y, DPG_COLOUR1_G_Y) &&
         H_GET (DPG_COLOUR_B_CB, DPG_COLOUR0_B_CB) == H_GET (DPG_COLOUR_B_CB, DPG_COLOUR1_B_CB);
}

static void test_blanked_means_blank (hegel_testcase *tc)
{
  struct output_pixel_processor *opp = h_setup (&h_regs_dcn20);
  /* start from video mode: DPG off */
  enum controller_dp_test_pattern p = h_draw_pattern (tc);
  enum controller_dp_color_space cs = h_draw_cspace (tc);
  enum dc_color_depth d = h_draw_depth (tc);
  struct tg_color c = h_draw_color10 (tc);
  int w = hegel_draw_int (tc, 1, 7680);
  int h = hegel_draw_int (tc, 1, 4320);
  char note[128];
  snprintf (note, sizeof note, "pattern=%d cspace=%d depth=%d w=%d h=%d", p, cs, d, w, h);
  hegel_note (tc, note);

  opp->funcs->opp_set_disp_pattern_generator (opp, p, cs, d, &c, w, h, 0, false);
  H_PUT (DPG_STATUS, DPG_DOUBLE_BUFFER_PENDING, 0);
  H_ASSERT_CLEAN ("set pattern");

  bool blanked = opp->funcs->dpg_is_blanked (opp);
  if (blanked)
    HEGEL_ASSERT (shows_solid_colour (),
                  "dpg_is_blanked() true while DPG shows pattern %d (DPG_MODE=%u): "
                  "the blank-pixel path would skip blanking", p,
                  (unsigned) H_GET (DPG_CONTROL, DPG_MODE));
  if (p == CONTROLLER_DP_TEST_PATTERN_SOLID_COLOR)
    HEGEL_ASSERT (blanked, "solid colour programmed and latched, but not blanked");
}

int main (void)
{
  hegel_run_test_n (test_blanked_means_blank, 500);
  return 0;
}
