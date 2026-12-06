/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model test of opp2_set_disp_pattern_generator over the whole register
** file.  From arbitrary (stale) register contents and any pattern / colour
** space / depth / colour / size / offset / dyn-exp flag, the registers after
** the call must equal a model written from the function's documented intent:
**   - DPG_DIMENSIONS and DPG_OFFSET_SEGMENT are SET (unlisted bits cleared);
**   - colour squares: EN, mode by colour space, CEA/VESA range, depth,
**     VRES = HRES = 6, other DPG_CONTROL bits kept;
**   - bars: colour 1 = white, colour 0 = black, each MSB-aligned to the
**     requested bpc ("DPG_COLOUR registers are 16-bit MSB aligned");
**   - ramp: single ramp for 6/8 bpc, dual for 10/12, one gradation =
**     2^(16 - bpc), start points 384 / 1920 for the dual ramps;
**   - video mode: the DPG registers zeroed;
**   - solid colour: blank colour c << 6 in both slots, EN + HORIZONTALBARS;
**   - FMT_DYNAMIC_EXP_EN only touched when the flag asks for it;
**   - no other register written, no field value truncated by its mask. */
#include "opp_harness.h"

static uint32_t model[FAKE_NREG];

#define M_PUT(reg, field, v) \
  (model[H_ADDR (reg)] = (model[H_ADDR (reg)] & ~h_mask.field) | \
                         (h_mask.field & ((uint32_t) (v) << h_shift.field)))
#define M_CLEAR(reg) (model[H_ADDR (reg)] = 0)

static void model_pattern (enum controller_dp_test_pattern p, enum controller_dp_color_space cs,
                           enum dc_color_depth d, const struct tg_color *c,
                           int w, int h, int off, bool flag)
{
  unsigned bpc = h_dst_bpc (d);
  enum test_pattern_color_format bd = h_bit_depth (d);
  bool squares = p == CONTROLLER_DP_TEST_PATTERN_COLORSQUARES ||
                 p == CONTROLLER_DP_TEST_PATTERN_COLORSQUARES_CEA;
  bool bars = p == CONTROLLER_DP_TEST_PATTERN_VERTICALBARS ||
              p == CONTROLLER_DP_TEST_PATTERN_HORIZONTALBARS;
  bool ramp = p == CONTROLLER_DP_TEST_PATTERN_COLORRAMP;

  if (flag) {
    if ((squares || bars || ramp) && d == COLOR_DEPTH_121212)
      M_PUT (FMT_DYNAMIC_EXP_CNTL, FMT_DYNAMIC_EXP_EN, 0);
    if (p == CONTROLLER_DP_TEST_PATTERN_VIDEOMODE)
      M_PUT (FMT_DYNAMIC_EXP_CNTL, FMT_DYNAMIC_EXP_EN, 1);
  }

  M_CLEAR (DPG_DIMENSIONS);
  M_PUT (DPG_DIMENSIONS, DPG_ACTIVE_WIDTH, w);
  M_PUT (DPG_DIMENSIONS, DPG_ACTIVE_HEIGHT, h);
  M_CLEAR (DPG_OFFSET_SEGMENT);
  M_PUT (DPG_OFFSET_SEGMENT, DPG_X_OFFSET, off);
  M_PUT (DPG_OFFSET_SEGMENT, DPG_SEGMENT_WIDTH, 0);

  if (squares) {
    uint32_t mode = cs == CONTROLLER_DP_COLOR_SPACE_YCBCR601 ? TEST_PATTERN_MODE_COLORSQUARES_YCBCR601
                  : cs == CONTROLLER_DP_COLOR_SPACE_YCBCR709 ? TEST_PATTERN_MODE_COLORSQUARES_YCBCR709
                  : TEST_PATTERN_MODE_COLORSQUARES_RGB;
    M_PUT (DPG_CONTROL, DPG_EN, 1);
    M_PUT (DPG_CONTROL, DPG_MODE, mode);
    M_PUT (DPG_CONTROL, DPG_DYNAMIC_RANGE,
           p == CONTROLLER_DP_TEST_PATTERN_COLORSQUARES_CEA ? TEST_PATTERN_DYN_RANGE_CEA
                                                            : TEST_PATTERN_DYN_RANGE_VESA);
    M_PUT (DPG_CONTROL, DPG_BIT_DEPTH, bd);
    M_PUT (DPG_CONTROL, DPG_VRES, 6);
    M_PUT (DPG_CONTROL, DPG_HRES, 6);
  } else if (bars) {
    uint32_t white = (((1u << bpc) - 1) << (16 - bpc)) & 0xffff;
    M_CLEAR (DPG_COLOUR_R_CR);
    M_PUT (DPG_COLOUR_R_CR, DPG_COLOUR1_R_CR, white);
    M_CLEAR (DPG_COLOUR_G_Y);
    M_PUT (DPG_COLOUR_G_Y, DPG_COLOUR1_G_Y, white);
    M_CLEAR (DPG_COLOUR_B_CB);
    M_PUT (DPG_COLOUR_B_CB, DPG_COLOUR1_B_CB, white);
    M_PUT (DPG_CONTROL, DPG_EN, 1);
    M_PUT (DPG_CONTROL, DPG_MODE, p == CONTROLLER_DP_TEST_PATTERN_VERTICALBARS
                                    ? TEST_PATTERN_MODE_VERTICALBARS
                                    : TEST_PATTERN_MODE_HORIZONTALBARS);
    M_PUT (DPG_CONTROL, DPG_DYNAMIC_RANGE, 0);
    M_PUT (DPG_CONTROL, DPG_BIT_DEPTH, bd);
    M_PUT (DPG_CONTROL, DPG_VRES, 0);
    M_PUT (DPG_CONTROL, DPG_HRES, 0);
  } else if (ramp) {
    unsigned inc = 16 - bpc;
    bool dual = bpc >= 10;
    M_CLEAR (DPG_RAMP_CONTROL);
    M_PUT (DPG_RAMP_CONTROL, DPG_RAMP0_OFFSET,
           bpc == 10 ? (384u << inc) : bpc == 12 ? (1920u << inc) : 0);
    M_PUT (DPG_RAMP_CONTROL, DPG_INC0, inc);
    M_PUT (DPG_RAMP_CONTROL, DPG_INC1, bpc == 10 ? inc + 2 : bpc == 12 ? inc + 4 : 0);
    M_PUT (DPG_CONTROL, DPG_VRES, dual ? 5 : 6);
    M_PUT (DPG_CONTROL, DPG_HRES, bpc == 6 ? 6 : 8);
    M_PUT (DPG_CONTROL, DPG_EN, 1);
    M_PUT (DPG_CONTROL, DPG_MODE, dual ? TEST_PATTERN_MODE_DUALRAMP_RGB
                                       : TEST_PATTERN_MODE_SINGLERAMP_RGB);
    M_PUT (DPG_CONTROL, DPG_DYNAMIC_RANGE, 0);
    M_PUT (DPG_CONTROL, DPG_BIT_DEPTH, bd);
  } else if (p == CONTROLLER_DP_TEST_PATTERN_VIDEOMODE) {
    M_CLEAR (DPG_CONTROL);
    M_CLEAR (DPG_COLOUR_R_CR);
    M_CLEAR (DPG_COLOUR_G_Y);
    M_CLEAR (DPG_COLOUR_B_CB);
    M_CLEAR (DPG_RAMP_CONTROL);
  } else if (p == CONTROLLER_DP_TEST_PATTERN_SOLID_COLOR) {
    M_CLEAR (DPG_COLOUR_R_CR);
    M_PUT (DPG_COLOUR_R_CR, DPG_COLOUR0_R_CR, (uint32_t) c->color_r_cr << 6);
    M_PUT (DPG_COLOUR_R_CR, DPG_COLOUR1_R_CR, (uint32_t) c->color_r_cr << 6);
    M_CLEAR (DPG_COLOUR_G_Y);
    M_PUT (DPG_COLOUR_G_Y, DPG_COLOUR0_G_Y, (uint32_t) c->color_g_y << 6);
    M_PUT (DPG_COLOUR_G_Y, DPG_COLOUR1_G_Y, (uint32_t) c->color_g_y << 6);
    M_CLEAR (DPG_COLOUR_B_CB);
    M_PUT (DPG_COLOUR_B_CB, DPG_COLOUR0_B_CB, (uint32_t) c->color_b_cb << 6);
    M_PUT (DPG_COLOUR_B_CB, DPG_COLOUR1_B_CB, (uint32_t) c->color_b_cb << 6);
    M_PUT (DPG_CONTROL, DPG_EN, 1);
    M_PUT (DPG_CONTROL, DPG_MODE, TEST_PATTERN_MODE_HORIZONTALBARS);
  }
}

static void test_model (hegel_testcase *tc)
{
  struct output_pixel_processor *opp = h_setup (&h_regs_dcn20);
  h_draw_regfile (tc);
  enum controller_dp_test_pattern p = h_draw_pattern (tc);
  enum controller_dp_color_space cs = h_draw_cspace (tc);
  enum dc_color_depth d = h_draw_depth (tc);
  struct tg_color c = h_draw_color10 (tc);
  int w = hegel_draw_int (tc, 0, 16383);
  int h = hegel_draw_int (tc, 0, 16383);
  int off = hegel_draw_int (tc, 0, 16383);
  bool flag = hegel_draw_bool (tc);
  char note[160];
  snprintf (note, sizeof note, "pattern=%d cspace=%d depth=%d w=%d h=%d off=%d flag=%d "
            "rgb=0x%x/0x%x/0x%x", p, cs, d, w, h, off, flag,
            c.color_r_cr, c.color_g_y, c.color_b_cb);
  hegel_note (tc, note);

  memcpy (model, fake_mmio, sizeof model);
  model_pattern (p, cs, d, &c, w, h, off, flag);

  opp->funcs->opp_set_disp_pattern_generator (opp, p, cs, d, &c, w, h, off, flag);
  H_ASSERT_CLEAN ("set_disp_pattern_generator");
  H_ASSERT_NO_OVERFLOW ("set_disp_pattern_generator");

  for (int a = 1; a < FAKE_NREG; a++)
    HEGEL_ASSERT (fake_mmio[a] == model[a], "register @%d: 0x%08x, model 0x%08x",
                  a, fake_mmio[a], model[a]);
}

int main (void)
{
  hegel_run_test_n (test_model, 2000);
  return 0;
}
