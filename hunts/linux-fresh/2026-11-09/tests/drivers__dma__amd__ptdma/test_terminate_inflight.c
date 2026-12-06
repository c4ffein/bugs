/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* terminate_all while a command is on the hardware, then the hardware
** finishes that command.
**
** For a PT device pt_terminate_all() only acknowledges the interrupt status
** and frees every descriptor (vchan_get_all_descriptors +
** vchan_dma_desc_free_list); it does not stop the queue, and
** pt->tdata.cmd still points at the pt_cmd embedded in the descriptor that
** was started last.  When that command's completion interrupt arrives,
** pt_check_status_trans() -> pt_do_cmd_complete() follows tdata.cmd: into
** freed memory if nothing was started since, or into the descriptor started
** after the terminate, which is then reported complete although its own
** command has not run.
** Properties: after terminate_all (+ synchronize) a late completion for the
** old command touches no freed memory (ASan), runs no callback of a
** terminated descriptor, and completes no descriptor before the hardware
** finished its command.  Expected red?. */
#include "ptdma_harness.h"

static void test_terminate_inflight (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  int before = hegel_draw_int (tc, 1, 4);
  for (int k = 0; k < before; k++)
    HEGEL_ASSERT (client_prep (pt, false, 256, DMA_PREP_INTERRUPT | DMA_CTRL_ACK) >= 0,
                  "prep failed");
  client_issue (pt);
  /* let some complete normally first */
  int done = hegel_draw_int (tc, 0, before - 1);
  for (int k = 0; k < done; k++)
    hw_complete (0, false);
  HEGEL_ASSERT (hw_count == 1, "%d commands in flight", hw_count);

  hegel_note (tc, "terminate_all with a command on the hardware");
  client_terminate (pt);

  int after = hegel_draw_int (tc, 0, 3);
  for (int k = 0; k < after; k++)
    HEGEL_ASSERT (client_prep (pt, false, 128, DMA_PREP_INTERRUPT | DMA_CTRL_ACK) >= 0,
                  "prep failed");
  if (after && HEGEL_DRAW_BOOL ()) {
    hegel_note (tc, "issue new work");
    client_issue (pt);
  }
  char msg[80];
  snprintf (msg, sizeof (msg), "%d done, terminated, %d new; old command completes", done, after);
  hegel_note (tc, msg);
  hw_complete (0, false); /* the old command */
  for (int i = 0; i < ncl; i++) {
    HEGEL_ASSERT (!(cl[i].terminated && cl[i].callbacks), "terminated desc %d got a callback", i);
    HEGEL_ASSERT (!cl[i].cb_before_hw, "desc %d reported complete before its command ran", i);
  }
  hw_head = hw_count = 0;
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_terminate_inflight, 300);
  return 0;
}
