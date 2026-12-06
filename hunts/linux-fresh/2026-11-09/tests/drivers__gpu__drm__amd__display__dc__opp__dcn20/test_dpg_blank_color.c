/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* opp2_dpg_set_blank_color: for a 10-bit tg_color (struct comment: "Maximum
** 10 bits color value"), both colour slots of each DPG_COLOUR_* register hold
** the component MSB-aligned in 16 bits (c << 6), reading back (field >> 6)
** gives the component, the low 6 bits are zero, and no register other than
** the three DPG_COLOUR_* ones is written.  Then the SOLID_COLOR test pattern,
** which is how dcn20_hwseq blanks a pipe, must leave the same colours, an
** enabled DPG in HORIZONTALBARS mode and the requested dimensions. */
#include "opp_harness.h"

static void check_colour (const char *which, uint32_t c0, uint32_t c1, uint16_t want)
{
  HEGEL_ASSERT (c0 == ((uint32_t) want << 6), "%s COLOUR0 = 0x%x, want 0x%x << 6", which, c0, want);
  HEGEL_ASSERT (c1 == ((uint32_t) want << 6), "%s COLOUR1 = 0x%x, want 0x%x << 6", which, c1, want);
  HEGEL_ASSERT ((c0 >> 6) == want && (c0 & 0x3f) == 0, "%s not MSB-aligned: 0x%x", which, c0);
}

static void test_blank_color (hegel_testcase *tc)
{
  struct output_pixel_processor *opp = h_setup (&h_regs_dcn20);
  h_draw_regfile (tc);
  struct tg_color c = h_draw_color10 (tc);
  bool via_pattern = hegel_draw_bool (tc);
  int w = hegel_draw_int (tc, 1, 16383);
  int h = hegel_draw_int (tc, 1, 16383);
  char note[160];
  snprintf (note, sizeof note, "color r=0x%x g=0x%x b=0x%x via_pattern=%d w=%d h=%d",
            c.color_r_cr, c.color_g_y, c.color_b_cb, via_pattern, w, h);
  hegel_note (tc, note);

  uint32_t before[FAKE_NREG];
  memcpy (before, fake_mmio, sizeof before);

  if (via_pattern)
    opp->funcs->opp_set_disp_pattern_generator (opp, CONTROLLER_DP_TEST_PATTERN_SOLID_COLOR,
                                                CONTROLLER_DP_COLOR_SPACE_UDEFINED,
                                                COLOR_DEPTH_UNDEFINED, &c, w, h, 0, false);
  else
    opp->funcs->opp_dpg_set_blank_color (opp, &c);

  H_ASSERT_CLEAN ("blank color");
  H_ASSERT_NO_OVERFLOW ("blank color");

  check_colour ("R", H_GET (DPG_COLOUR_R_CR, DPG_COLOUR0_R_CR),
                H_GET (DPG_COLOUR_R_CR, DPG_COLOUR1_R_CR), c.color_r_cr);
  check_colour ("G", H_GET (DPG_COLOUR_G_Y, DPG_COLOUR0_G_Y),
                H_GET (DPG_COLOUR_G_Y, DPG_COLOUR1_G_Y), c.color_g_y);
  check_colour ("B", H_GET (DPG_COLOUR_B_CB, DPG_COLOUR0_B_CB),
                H_GET (DPG_COLOUR_B_CB, DPG_COLOUR1_B_CB), c.color_b_cb);

  if (!via_pattern) {
    for (int a = 1; a < FAKE_NREG; a++) {
      if (a == (int) H_ADDR (DPG_COLOUR_R_CR) || a == (int) H_ADDR (DPG_COLOUR_G_Y) ||
          a == (int) H_ADDR (DPG_COLOUR_B_CB))
        continue;
      HEGEL_ASSERT (fake_mmio[a] == before[a], "register @%d changed by set_blank_color", a);
    }
  } else {
    HEGEL_ASSERT (H_GET (DPG_CONTROL, DPG_EN) == 1, "solid colour: DPG not enabled");
    HEGEL_ASSERT (H_GET (DPG_CONTROL, DPG_MODE) == TEST_PATTERN_MODE_HORIZONTALBARS,
                  "solid colour: mode %u", (unsigned) H_GET (DPG_CONTROL, DPG_MODE));
    HEGEL_ASSERT (H_GET (DPG_DIMENSIONS, DPG_ACTIVE_WIDTH) == (uint32_t) w,
                  "solid colour: width %u != %d",
                  (unsigned) H_GET (DPG_DIMENSIONS, DPG_ACTIVE_WIDTH), w);
    HEGEL_ASSERT (H_GET (DPG_DIMENSIONS, DPG_ACTIVE_HEIGHT) == (uint32_t) h,
                  "solid colour: height %u != %d",
                  (unsigned) H_GET (DPG_DIMENSIONS, DPG_ACTIVE_HEIGHT), h);
  }
}

int main (void)
{
  hegel_run_test_n (test_blank_color, 1000);
  return 0;
}
