/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* opp2_get_left_edge_extra_pixel_count / opp2_program_left_edge_extra_pixel:
** the count is 1 exactly for a non-primary pipe with 4:2:2 or 4:2:0 output
** when 1-tap chroma subsampling is not forced, else 0 (the 422 filter
** needs one extra left pixel from the neighbouring ODM segment); programming
** writes that count into FMT_422_CONTROL's field only, leaving its other
** bits and every other register alone, and the value fits the 1-bit field. */
#include "opp_harness.h"

static void test_left_edge (hegel_testcase *tc)
{
  struct output_pixel_processor *opp = h_setup (&h_regs_dcn20);
  h_draw_regfile (tc);
  enum dc_pixel_encoding enc =
    (enum dc_pixel_encoding) hegel_draw_int (tc, PIXEL_ENCODING_UNDEFINED, PIXEL_ENCODING_COUNT);
  bool primary = hegel_draw_bool (tc);
  h_dc.debug.force_chroma_subsampling_1tap = hegel_draw_bool (tc);
  char note[96];
  snprintf (note, sizeof note, "enc=%d primary=%d force_1tap=%d", enc, primary,
            h_dc.debug.force_chroma_subsampling_1tap);
  hegel_note (tc, note);

  uint32_t want = ((enc == PIXEL_ENCODING_YCBCR422 || enc == PIXEL_ENCODING_YCBCR420) &&
                   !primary && !h_dc.debug.force_chroma_subsampling_1tap) ? 1 : 0;
  uint32_t got = opp->funcs->opp_get_left_edge_extra_pixel_count (opp, enc, primary);
  HEGEL_ASSERT (got == want, "count %u, want %u", (unsigned) got, (unsigned) want);

  uint32_t before[FAKE_NREG];
  memcpy (before, fake_mmio, sizeof before);
  opp->funcs->opp_program_left_edge_extra_pixel (opp, enc, primary);
  H_ASSERT_CLEAN ("left edge");
  H_ASSERT_NO_OVERFLOW ("left edge");
  HEGEL_ASSERT (H_GET (FMT_422_CONTROL, FMT_LEFT_EDGE_EXTRA_PIXEL_COUNT) == want,
                "programmed %u, want %u",
                (unsigned) H_GET (FMT_422_CONTROL, FMT_LEFT_EDGE_EXTRA_PIXEL_COUNT),
                (unsigned) want);
  uint32_t a422 = H_ADDR (FMT_422_CONTROL);
  uint32_t m = h_mask.FMT_LEFT_EDGE_EXTRA_PIXEL_COUNT;
  HEGEL_ASSERT ((fake_mmio[a422] & ~m) == (before[a422] & ~m),
                "other FMT_422_CONTROL bits changed: 0x%x -> 0x%x", before[a422], fake_mmio[a422]);
  for (int a = 1; a < FAKE_NREG; a++)
    if (a != (int) a422)
      HEGEL_ASSERT (fake_mmio[a] == before[a], "register @%d changed", a);
}

int main (void)
{
  hegel_run_test_n (test_left_edge, 500);
  return 0;
}
