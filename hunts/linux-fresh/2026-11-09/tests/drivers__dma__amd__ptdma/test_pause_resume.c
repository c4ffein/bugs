/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* device_pause / device_resume on the PT channel, mixed with normal traffic.
**
** pt_pause() clears CMD_Q_RUN.  pt_resume() sets it again and, when the
** issued list is not empty, calls pt_cmd_callback(desc, 0) on its first
** descriptor; pt_handle_active_desc() treats a descriptor already issued to
** the hardware as finished, completes it and starts the next one, whether
** or not the hardware has actually finished it.  Separately, a completion
** interrupt that arrives while paused starts the next descriptor through
** pt_core_execute_cmd(), which sets CMD_Q_RUN again.
** Properties:
**   - no descriptor's callback runs before the hardware finished its command
**   - while paused (between pause and resume) no new descriptor is handed
**     to the hardware and the run bit stays clear
**   - every descriptor completes at most once; at most one command is on the
**     hardware; no issued work is left with an idle, running engine
** Expected red?. */
#include "ptdma_harness.h"

static void test_pause_resume (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  struct dma_chan *chan = pt_chan (pt);
  char msg[96];
  int nops = hegel_draw_int (tc, 1, 50);
  for (int op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 5);
    switch (kind) {
    case 0:
      if (ncl < MAX_CDESC) {
        int i = client_prep (pt, false, 1024, DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
        HEGEL_ASSERT (i >= 0, "prep failed");
        snprintf (msg, sizeof (msg), "prep #%d", i);
        hegel_note (tc, msg);
      }
      break;
    case 1:
      hegel_note (tc, "issue_pending");
      client_issue (pt);
      break;
    case 2:
    case 3:
      if (hw_count > 0) {
        hegel_note (tc, client_paused ? "hardware completes (paused)" : "hardware completes");
        hw_complete (0, false);
      }
      break;
    case 4:
      if (!client_paused) {
        hegel_note (tc, "pause");
        HEGEL_ASSERT (pt->dma_dev.device_pause (chan) == 0, "pause failed");
        client_paused = true;
      }
      break;
    case 5:
      if (client_paused) {
        hegel_note (tc, "resume");
        client_paused = false;
        HEGEL_ASSERT (pt->dma_dev.device_resume (chan) == 0, "resume failed");
      }
      break;
    }
    bool pending = false;
    for (int i = 0; i < ncl; i++) {
      HEGEL_ASSERT (cl[i].callbacks <= 1, "desc %d completed %d times", i, cl[i].callbacks);
      HEGEL_ASSERT (!cl[i].cb_before_hw, "desc %d reported complete before the hardware ran it",
                    i);
      if (cl[i].issued && cl[i].callbacks == 0)
        pending = true;
    }
    HEGEL_ASSERT (hw_pushed_while_paused == 0, "%d descriptors handed to the hardware while paused",
                  hw_pushed_while_paused);
    if (client_paused)
      HEGEL_ASSERT (!(QREG (CMD_Q_CONTROL_BASE) & CMD_Q_RUN), "run bit set while paused");
    HEGEL_ASSERT (hw_count <= 1, "%d commands on the hardware", hw_count);
    if (!client_paused)
      HEGEL_ASSERT (!pending || hw_count > 0, "issued work pending, engine idle");
  }
  hw_head = hw_count = 0;
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_pause_resume, 1000);
  return 0;
}
