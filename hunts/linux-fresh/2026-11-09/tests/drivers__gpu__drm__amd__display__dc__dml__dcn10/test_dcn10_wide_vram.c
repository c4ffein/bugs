/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Boundary of the channel sanity check: for ANY VRAM width the firmware
** reports (0 .. UINT32_MAX), the ASSERT(number_of_channels < 3) fires
** exactly when width / 64 >= 3 (width >= 192), and number_of_channels never
** ends up 0 or negative (the int conversion of width / 64 must not wrap:
** widths >= 2^37 do not fit a u32, but width / 64 up to 2^26 must stay
** positive). */
#include "dcn10_harness.h"

static void test_wide (hegel_testcase *tc)
{
  struct dcn_case *c = hegel_alloc (tc, sizeof *c);
  uint32_t w;

  memset (&dcn_w, 0, sizeof dcn_w);
  dcn_draw_case (tc, c, 0, UINT32_MAX);
  if (hegel_draw_bool (tc))
    c->ctx.asic_id.vram_width = (uint32_t) hegel_draw_int (tc, 120, 260);
  w = c->ctx.asic_id.vram_width;
  dcn_note_case (tc, c);
  dcn_w.fp_depth = 1;
  dcn10_resource_construct_fp (&c->dc);
  HEGEL_ASSERT ((dcn_w.asserts != 0) == (w / 64 >= 3), "width %u: %d ASSERTs", w, dcn_w.asserts);
  HEGEL_ASSERT (c->soc.number_of_channels >= 1, "width %u: %d channels", w,
                c->soc.number_of_channels);
}

int main (void)
{
  hegel_run_test_n (test_wide, 500);
  return 0;
}
