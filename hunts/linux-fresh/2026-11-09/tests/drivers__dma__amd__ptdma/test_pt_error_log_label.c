/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract: the PTDMA error line names the error the hardware reported.
**
** pt_log_error() prints "PTDMA error: %s (0x%x)" with pt_error_codes[e] and
** e.  The table's strings carry their own code ("ERR 03:
** ILLEGAL_FUNCTION_TYPE", "ERR 43: LSB_PARITY_ERR"), but it is indexed by e
** and lists only some codes, so from e = 2 on the label names a different
** code than the one printed next to it (e = 2 prints "ERR 03: ..." with
** "(0x2)").  The property: for every in-table index e (1..25, so this test
** stays clear of the out-of-bounds read test_pt_error_log_bounds.c checks),
** the decimal code in the label equals e.  Expected red? (e = 2). */
#include "ptdma_harness.h"

static void test_error_log_label (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  u32 code = (u32)hegel_draw_int (tc, 1, (int)ARRAY_SIZE (pt_error_codes) - 1);

  int i = client_prep (pt, false, 512, DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
  HEGEL_ASSERT (i == 0, "prep failed");
  client_issue (pt);
  HEGEL_ASSERT (hw_complete (code, false) == 0, "no command completed");
  hegel_note (tc, shim_last_log);

  unsigned int label = 0, printed = 0;
  int got = sscanf (shim_last_log, "PTDMA error: ERR %u", &label);
  HEGEL_ASSERT (got == 1, "log line has no ERR label: %s", shim_last_log);
  const char *paren = strrchr (shim_last_log, '(');
  HEGEL_ASSERT (paren && sscanf (paren, "(0x%x)", &printed) == 1, "no code in: %s",
                shim_last_log);
  HEGEL_ASSERT (printed == code, "printed code 0x%x, reported 0x%x", printed, code);
  HEGEL_ASSERT (label == code, "error 0x%x logged as \"ERR %02u\": %s", code, label,
                shim_last_log);
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_error_log_label, 200);
  return 0;
}
