/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* DMA_PREP_INTERRUPT is per descriptor; the PT driver keeps it per device.
**
** pt_alloc_dma_desc() stores !!(flags & DMA_PREP_INTERRUPT) in
** pt->cmd_q.int_en when a descriptor is *prepared*, and
** pt_core_perform_passthru() reads int_en when a descriptor is *started*
** to enable or disable the queue interrupts.  A descriptor prepared with
** DMA_PREP_INTERRUPT therefore runs with interrupts off if any descriptor
** prepared after it did not ask for one, and its completion is only noticed
** when someone polls tx_status().
** Properties, with the flag drawn per descriptor:
**   - whenever the command on the hardware belongs to a descriptor prepared
**     with DMA_PREP_INTERRUPT, queue interrupts are enabled once the driver
**     call that started it returns
**   - such a descriptor's callback runs when the hardware finishes it,
**     without any tx_status() poll
** (in-tree clients pass the same flags to every descriptor of a channel, so
** this is a dmaengine-contract finding).  Expected red?. */
#include "ptdma_harness.h"

static void test_int_flag_mix (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  char msg[96];
  int nops = hegel_draw_int (tc, 1, 40);
  for (int op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 3);
    if (kind == 0 && ncl < MAX_CDESC) {
      bool intr = HEGEL_DRAW_BOOL ();
      int i = client_prep (pt, false, 2048, (intr ? DMA_PREP_INTERRUPT : 0) | DMA_CTRL_ACK);
      HEGEL_ASSERT (i >= 0, "prep failed");
      snprintf (msg, sizeof (msg), "prep #%d %s", i, intr ? "with interrupt" : "polled");
      hegel_note (tc, msg);
    } else if (kind == 1) {
      hegel_note (tc, "issue_pending");
      client_issue (pt);
    } else if (kind == 2 && hw_count > 0) {
      int owner = hw_fifo[hw_head].owner;
      bool want_irq = owner >= 0 && (cl[owner].flags & DMA_PREP_INTERRUPT);
      hegel_note (tc, "hardware completes");
      hw_complete (0, false);
      if (want_irq)
        HEGEL_ASSERT (cl[owner].callbacks == 1,
                      "desc %d (DMA_PREP_INTERRUPT) finished on the hardware but no callback",
                      owner);
    } else if (kind == 3 && ncl > 0) {
      int i = hegel_draw_int (tc, 0, ncl - 1);
      hegel_note (tc, "poll tx_status");
      (void)client_status (pt, i);
    }
    if (hw_count > 0) {
      int owner = hw_fifo[hw_head].owner;
      if (owner >= 0 && (cl[owner].flags & DMA_PREP_INTERRUPT))
        HEGEL_ASSERT (hw_irq_enabled (),
                      "desc %d (DMA_PREP_INTERRUPT) runs with queue interrupts disabled", owner);
    }
    for (int i = 0; i < ncl; i++)
      HEGEL_ASSERT (cl[i].callbacks <= 1 && !cl[i].cb_before_hw, "desc %d completion wrong", i);
  }
  hw_head = hw_count = 0;
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_int_flag_mix, 1000);
  return 0;
}
