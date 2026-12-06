/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The file's own rule (its DOC comment): every public function checks it
** runs under FP protection with dc_assert_fp_enabled().  For any input:
** dcn10_resource_construct_fp makes the check (once), and the check
** ASSERTs exactly when the FP depth is 0 (no DC_FP_START), so with
** protection and a valid width no ASSERT fires, and without protection
** one does. */
#include "dcn10_harness.h"

static void test_fp_guard (hegel_testcase *tc)
{
  struct dcn_case *c = hegel_alloc (tc, sizeof *c);
  int depth;

  memset (&dcn_w, 0, sizeof dcn_w);
  dcn_draw_case (tc, c, 0, 191);
  depth = hegel_draw_int (tc, 0, 3);
  dcn_note_case (tc, c);
  dcn_w.fp_depth = depth;
  dcn10_resource_construct_fp (&c->dc);
  HEGEL_ASSERT (dcn_w.fp_checks == 1, "%d FP-protection checks, expected 1", dcn_w.fp_checks);
  if (depth == 0)
    HEGEL_ASSERT (dcn_w.asserts == 1, "no FP protection but %d ASSERTs", dcn_w.asserts);
  else
    HEGEL_ASSERT (dcn_w.asserts == 0, "FP depth %d: ASSERT %s", depth, dcn_w.assert_site);
}

int main (void)
{
  hegel_run_test_n (test_fp_guard, 300);
  return 0;
}
