/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The DMA_INTERRUPT capability: pt_dmaengine_register() advertises it and
** sets device_prep_dma_interrupt = pt_prep_dma_interrupt.
**
** pt_prep_dma_interrupt() only calls pt_alloc_dma_desc(), which zeroes the
** descriptor and sets desc->pt, but never desc->pt_cmd.pt (pt_create_desc()
** does that for memcpy).  When the descriptor reaches the head of the issued
** list, pt_cmd_callback() -> pt_dma_start_desc() reads pt = pt_cmd->pt (NULL)
** and pt_get_cmd_queue(pt, chan) dereferences it.
** Property: a client may interleave interrupt descriptors with memcpy
** descriptors (as async_tx does with device_prep_dma_interrupt); every
** descriptor is completed exactly once, in order, the interrupt descriptor's
** callback running after the memcpys before it, and nothing crashes.
** Expected red? (NULL dereference when an interrupt descriptor is started). */
#include "ptdma_harness.h"

static void test_prep_interrupt (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  HEGEL_ASSERT (pt->dma_dev.cap_mask.bits[0] & (1UL << DMA_INTERRUPT),
                "DMA_INTERRUPT not advertised");
  int n = hegel_draw_int (tc, 1, 6);
  char msg[64];
  for (int k = 0; k < n; k++) {
    bool intr = HEGEL_DRAW_BOOL ();
    int i = client_prep (pt, intr, 512, DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
    HEGEL_ASSERT (i == k, "prep %d failed", k);
    snprintf (msg, sizeof (msg), "#%d %s", k, intr ? "interrupt" : "memcpy");
    hegel_note (tc, msg);
  }
  hegel_note (tc, "issue_pending");
  client_issue (pt);
  for (int guard = 0; guard < 4 * n && hw_count > 0; guard++)
    hw_complete (0, false);
  for (int i = 0; i < ncl; i++) {
    HEGEL_ASSERT (cl[i].callbacks == 1, "desc #%d (%s) completed %d times", i,
                  cl[i].is_intr ? "interrupt" : "memcpy", cl[i].callbacks);
    if (i > 0)
      HEGEL_ASSERT (cl[i - 1].cb_seq < cl[i].cb_seq, "desc #%d completed before #%d", i, i - 1);
  }
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_prep_interrupt, 300);
  return 0;
}
