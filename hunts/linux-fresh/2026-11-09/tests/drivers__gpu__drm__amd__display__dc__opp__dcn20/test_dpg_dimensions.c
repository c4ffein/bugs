/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* DPG_DIMENSIONS programming: opp2_program_dpg_dimensions(w, h) and the
** dimensions opp2_set_disp_pattern_generator writes for the same w, h
** produce the same register value; reading the fields back gives w and h
** for every size the 14-bit fields hold (ODM halves included: the caller
** passes otg_active_width / 2); the bits outside the two fields are zero
** (REG_SET from 0); program_dpg_dimensions writes no other register. */
#include "opp_harness.h"

static void test_dims (hegel_testcase *tc)
{
  struct output_pixel_processor *opp = h_setup (&h_regs_dcn20);
  h_draw_regfile (tc);
  uint32_t w = (uint32_t) hegel_draw_int (tc, 0, 16383);
  uint32_t h = (uint32_t) hegel_draw_int (tc, 0, 16383);
  if (hegel_draw_bool (tc))
    w /= 2;   /* two-OPP ODM split, as dcn20_init_blank does */
  enum controller_dp_test_pattern p = h_draw_pattern (tc);
  char note[96];
  snprintf (note, sizeof note, "w=%u h=%u pattern=%d", w, h, p);
  hegel_note (tc, note);

  uint32_t before[FAKE_NREG];
  memcpy (before, fake_mmio, sizeof before);
  opp->funcs->opp_program_dpg_dimensions (opp, w, h);
  H_ASSERT_CLEAN ("program_dpg_dimensions");
  H_ASSERT_NO_OVERFLOW ("program_dpg_dimensions");
  uint32_t direct = fake_mmio[H_ADDR (DPG_DIMENSIONS)];
  HEGEL_ASSERT (H_GET (DPG_DIMENSIONS, DPG_ACTIVE_WIDTH) == w, "width read back %u != %u",
                (unsigned) H_GET (DPG_DIMENSIONS, DPG_ACTIVE_WIDTH), w);
  HEGEL_ASSERT (H_GET (DPG_DIMENSIONS, DPG_ACTIVE_HEIGHT) == h, "height read back %u != %u",
                (unsigned) H_GET (DPG_DIMENSIONS, DPG_ACTIVE_HEIGHT), h);
  HEGEL_ASSERT ((direct & ~(h_mask.DPG_ACTIVE_WIDTH | h_mask.DPG_ACTIVE_HEIGHT)) == 0,
                "stale bits survive in DPG_DIMENSIONS: 0x%x", direct);
  for (int a = 1; a < FAKE_NREG; a++)
    if (a != (int) H_ADDR (DPG_DIMENSIONS))
      HEGEL_ASSERT (fake_mmio[a] == before[a], "register @%d changed", a);

  struct tg_color c = { 0, 0, 0 };
  fake_mmio[H_ADDR (DPG_DIMENSIONS)] = before[H_ADDR (DPG_DIMENSIONS)];
  opp->funcs->opp_set_disp_pattern_generator (opp, p, CONTROLLER_DP_COLOR_SPACE_RGB,
                                              COLOR_DEPTH_888, &c, (int) w, (int) h, 0, false);
  HEGEL_ASSERT (fake_mmio[H_ADDR (DPG_DIMENSIONS)] == direct,
                "pattern %d programs DPG_DIMENSIONS 0x%x, program_dpg_dimensions 0x%x", p,
                fake_mmio[H_ADDR (DPG_DIMENSIONS)], direct);
}

int main (void)
{
  hegel_run_test_n (test_dims, 1000);
  return 0;
}
