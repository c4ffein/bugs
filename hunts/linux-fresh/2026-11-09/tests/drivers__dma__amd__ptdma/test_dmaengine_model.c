/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The PT dmaengine channel (ptdma-dmaengine.c over virt-dma.c) against a
** client model, with the mock hardware queue of ptdma_harness.h.
**
** Ops, in a drawn order: prep+submit a memcpy (DMA_PREP_INTERRUPT |
** DMA_CTRL_ACK, as ntb_transport and dmatest do), issue_pending, the
** hardware finishing its oldest command (IRQ), tx_status of a cookie, and
** terminate_all + synchronize (here the hardware is assumed to drop what it
** had in flight; test_terminate_inflight.c covers the other case).
** After every op:
**   - each descriptor's callback runs at most once, only after the hardware
**     finished its command, never for a terminated descriptor, and
**     callbacks run in submission order
**   - at most one command is on the hardware (the driver serialises)
**   - no stall: if issued work is pending, a command is on the hardware
**   - tx_status() is DMA_COMPLETE exactly for the descriptors whose
**     callback ran (live ones), DMA_IN_PROGRESS otherwise
**   - descriptors allocated == prepared - completed - terminated
** At the end the channel is torn down and the descriptor cache must be
** empty (kmem_cache_destroy WARNs otherwise).  Expected green. */
#include "ptdma_harness.h"

static void model_check (struct pt_device *pt)
{
  long live = 0;
  bool pending = false;
  for (int i = 0; i < ncl; i++) {
    struct cdesc *c = &cl[i];
    HEGEL_ASSERT (c->callbacks <= 1, "desc %d: %d callbacks", i, c->callbacks);
    HEGEL_ASSERT (!c->cb_before_hw, "desc %d completed before the hardware finished it", i);
    HEGEL_ASSERT (!(c->terminated && c->callbacks), "desc %d: callback after terminate", i);
    if (!c->terminated && c->callbacks == 0)
      live++;
    if (c->issued && !c->terminated && c->callbacks == 0)
      pending = true;
    for (int j = 0; j < i; j++)
      if (cl[j].callbacks && c->callbacks)
        HEGEL_ASSERT (cl[j].cb_seq < c->cb_seq, "desc %d completed before earlier desc %d", i, j);
  }
  HEGEL_ASSERT (hw_count <= 1, "%d commands on the hardware at once", hw_count);
  HEGEL_ASSERT (!pending || hw_count > 0, "issued work pending but the hardware is idle");
  HEGEL_ASSERT (pt->dma_desc_cache->live == live, "%ld descriptors allocated, model %ld",
                pt->dma_desc_cache->live, live);
}

static void test_model (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  char msg[96];
  int nops = hegel_draw_int (tc, 1, 80);
  for (int op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 9);
    if (kind <= 2) { /* prep + submit */
      if (ncl >= MAX_CDESC)
        continue;
      size_t len = (size_t)hegel_draw_int (tc, 1, 1 << 16);
      int i = client_prep (pt, false, len, DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
      HEGEL_ASSERT (i >= 0, "prep failed");
      snprintf (msg, sizeof (msg), "prep #%d len %zu cookie %d", i, len, cl[i].cookie);
      hegel_note (tc, msg);
      for (int j = 0; j < i; j++)
        if (!cl[j].terminated)
          HEGEL_ASSERT (cl[j].cookie != cl[i].cookie, "cookie %d reused", cl[i].cookie);
    } else if (kind <= 4) {
      hegel_note (tc, "issue_pending");
      client_issue (pt);
    } else if (kind <= 7) {
      if (hw_count == 0)
        continue;
      hegel_note (tc, "hardware completes");
      int owner = hw_complete (0, false);
      HEGEL_ASSERT (owner >= 0, "hardware completed a command no descriptor owns");
    } else if (kind == 8) {
      if (ncl == 0)
        continue;
      int i = hegel_draw_int (tc, 0, ncl - 1);
      if (cl[i].terminated)
        continue;
      enum dma_status st = client_status (pt, i);
      snprintf (msg, sizeof (msg), "tx_status #%d -> %d", i, st);
      hegel_note (tc, msg);
      HEGEL_ASSERT (st == (cl[i].callbacks ? DMA_COMPLETE : DMA_IN_PROGRESS),
                    "tx_status #%d = %d, callbacks %d", i, st, cl[i].callbacks);
    } else {
      hegel_note (tc, "terminate_all (hardware drops its queue)");
      hw_head = hw_count = 0; /* the model's assumption, see the header */
      client_terminate (pt);
    }
    model_check (pt);
  }
  hw_head = hw_count = 0;
  pt_teardown (pt);
  HEGEL_ASSERT (shim_cache_live == 0, "descriptor cache not destroyed");
  HEGEL_ASSERT (shim_irq_live == 0, "IRQ not freed");
  HEGEL_ASSERT (shim_coherent_live == 0, "command queue memory not freed");
}

int main (void)
{
  hegel_run_test_n (test_model, 1000);
  return 0;
}
