/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness: a hardware error completion with any 6-bit error code.
**
** pt_check_status_trans() (ptdma-dev.c) takes cmd_error =
** CMD_Q_ERROR(q_status) = q_status & 0x3f, i.e. 0..63, and
** pt_do_cmd_complete() -> pt_log_error() prints pt_error_codes[e] with no
** bound check; the table has 26 entries.  (The CCP driver this one is based
** on checks e < ARRAY_SIZE(ccp_error_codes) before indexing.)  The property:
** for every error code the 6-bit field can hold, completing a command with
** that error logs one line and runs the client's callback without reading
** outside pt_error_codes[] (ASan: global-buffer-overflow).
** Expected red? for codes 26..63 — the table itself names codes up to 43. */
#include "ptdma_harness.h"

static void test_error_log_bounds (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  u32 code = (u32)hegel_draw_int (tc, 1, 63);
  u32 high = (u32)hegel_draw_int (tc, 0, 0xffff) << 6; /* other q_status bits */
  char msg[64];
  snprintf (msg, sizeof (msg), "hardware error code %u (q_status 0x%x)", code, high | code);
  hegel_note (tc, msg);

  int i = client_prep (pt, false, 4096, DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
  HEGEL_ASSERT (i == 0, "prep failed");
  client_issue (pt);
  HEGEL_ASSERT (cl[0].hw_started, "descriptor never reached the hardware");

  int logs = shim_log_count;
  int owner = hw_complete (high | code, false);
  HEGEL_ASSERT (owner == 0, "hardware completed an unknown command");
  HEGEL_ASSERT (shim_log_count == logs + 1, "error completion logged %d lines",
                shim_log_count - logs);
  HEGEL_ASSERT (strstr (shim_last_log, "PTDMA error") != NULL, "unexpected log: %s",
                shim_last_log);
  HEGEL_ASSERT (cl[0].callbacks == 1, "callback ran %d times", cl[0].callbacks);
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_error_log_bounds, 300);
  return 0;
}
