/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* opp2_dpg_is_blanked / opp2_dpg_is_pending against the DPG_CONTROL /
** DPG_STATUS register contents: blanked == (EN && !pending), pending ==
** (EN && pending), never both, both false when the DPG is off, and neither
** call writes any register.  Register contents are arbitrary (stale
** hardware state), so this also checks the readers mask the fields. */
#include "opp_harness.h"

static void test_status (hegel_testcase *tc)
{
  struct output_pixel_processor *opp = h_setup (&h_regs_dcn20);
  h_draw_regfile (tc);
  uint32_t before[FAKE_NREG];
  memcpy (before, fake_mmio, sizeof before);

  uint32_t en = H_GET (DPG_CONTROL, DPG_EN);
  uint32_t pend = H_GET (DPG_STATUS, DPG_DOUBLE_BUFFER_PENDING);
  char note[96];
  snprintf (note, sizeof note, "DPG_CONTROL=0x%x DPG_STATUS=0x%x",
            fake_mmio[H_ADDR (DPG_CONTROL)], fake_mmio[H_ADDR (DPG_STATUS)]);
  hegel_note (tc, note);

  bool blanked = opp->funcs->dpg_is_blanked (opp);
  bool pending = opp->funcs->dpg_is_pending (opp);
  H_ASSERT_CLEAN ("dpg status");

  HEGEL_ASSERT (blanked == (en == 1 && pend == 0), "is_blanked=%d with EN=%u pending=%u",
                blanked, (unsigned) en, (unsigned) pend);
  HEGEL_ASSERT (pending == (en == 1 && pend == 1), "is_pending=%d with EN=%u pending=%u",
                pending, (unsigned) en, (unsigned) pend);
  HEGEL_ASSERT (!(blanked && pending), "blanked and pending at once");
  HEGEL_ASSERT (memcmp (before, fake_mmio, sizeof before) == 0, "status query wrote a register");
}

int main (void)
{
  hegel_run_test_n (test_status, 1000);
  return 0;
}
