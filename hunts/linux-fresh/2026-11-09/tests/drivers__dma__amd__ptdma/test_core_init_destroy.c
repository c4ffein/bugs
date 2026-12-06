/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* pt_core_init() / pt_core_destroy() (ptdma-dev.c) with allocation and
** registration failures injected at every step.
**
** Resources pt_core_init() takes: a dma_pool (dma_pool_create), the command
** queue (dma_alloc_coherent), the IRQ (request_irq), then in
** pt_dmaengine_register() the channel and cache name (devm), the
** descriptor cache (kmem_cache_create) and the dmaengine registration.
** Properties:
**   - a failed init returns a negative errno and leaves none of the
**     non-devm resources behind (pool, queue memory, IRQ, cache, registration)
**   - a successful init followed by the channel's free_chan_resources and
**     pt_core_destroy() releases all of them too
** pt_core_destroy() never calls dma_pool_destroy() for the pool
** pt_core_init() created (only the init error path does), so the second
** property is expected to fail: the pool leaks on every device removal.
** Expected red? (pool leak after destroy). */
#include "ptdma_harness.h"

static void test_init_destroy (hegel_testcase *tc)
{
  shim_reset ();
  struct pt_device *pt = shim_zalloc_aligned (sizeof (*pt));
  pt->dev = &shim_device;
  pt->io_regs = shim_regs;
  pt->pt_irq = 42;
  INIT_LIST_HEAD (&pt->cmd);
  hw_pt = pt;

  /* 0 none, 1 pool, 2 coherent, 3 irq, 4 devm chan, 5 devm name, 6 cache, 7 register */
  int fail = hegel_draw_int (tc, 0, 7);
  static const char *names[] = { "none", "dma_pool_create", "dma_alloc_coherent", "request_irq",
                                 "devm chan", "devm_kasprintf", "kmem_cache_create",
                                 "dma_async_device_register" };
  hegel_note (tc, names[fail]);
  switch (fail) {
  case 1: shim_fail_pool = 0; break;
  case 2: shim_fail_coherent = 0; break;
  case 3: shim_fail_irq = 0; break;
  case 4: shim_fail_devm = 0; break;
  case 5: shim_fail_devm = 1; break;
  case 6: shim_fail_kmem_create = 0; break;
  case 7: shim_fail_register = 0; break;
  }

  int ret = pt_core_init (pt);
  if (fail) {
    HEGEL_ASSERT (ret < 0, "init with %s failing returned %d", names[fail], ret);
    HEGEL_ASSERT (shim_pool_live == 0, "failed init left %ld dma pools", shim_pool_live);
    HEGEL_ASSERT (shim_coherent_live == 0, "failed init left the queue memory");
    HEGEL_ASSERT (shim_irq_live == 0, "failed init left the IRQ requested");
    HEGEL_ASSERT (shim_cache_live == 0, "failed init left the descriptor cache");
    HEGEL_ASSERT (shim_registered == 0, "failed init left the dma device registered");
    return;
  }
  HEGEL_ASSERT (ret == 0, "init returned %d", ret);
  HEGEL_ASSERT (shim_registered == 1 && shim_irq_live == 1, "init did not register everything");

  /* optionally use the channel once */
  if (HEGEL_DRAW_BOOL ()) {
    int i = client_prep (pt, false, 64, DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
    HEGEL_ASSERT (i == 0, "prep failed");
    client_issue (pt);
    if (HEGEL_DRAW_BOOL ())
      hw_complete (0, false);
    hw_head = hw_count = 0;
  }
  pt_teardown (pt);
  HEGEL_ASSERT (shim_registered == 0, "dma device still registered after destroy");
  HEGEL_ASSERT (shim_irq_live == 0, "IRQ still requested after destroy");
  HEGEL_ASSERT (shim_coherent_live == 0, "queue memory not freed by destroy");
  HEGEL_ASSERT (shim_cache_live == 0, "descriptor cache not destroyed");
  HEGEL_ASSERT (shim_pool_live == 0, "dma pool created by pt_core_init not destroyed by "
                                     "pt_core_destroy (%ld left)", shim_pool_live);
}

int main (void)
{
  hegel_run_test_n (test_init_destroy, 300);
  return 0;
}
