/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Differential: ae4_core_queue_full() (ptdma-dmaengine.c) against a model
** of the AE4 ring.
**
** The AE4 queue has CMD_Q_LEN = 32 slots: ae4_core_execute_cmd() advances
** tail_wi modulo CMD_Q_LEN, ae4dma-dev.c programs AE4_MAX_IDX_OFF with
** CMD_Q_LEN and advances dridx modulo CMD_Q_LEN.  ae4_core_queue_full()
** computes the occupancy modulo MAX_CMD_QLEN = 100 instead, and calls the
** queue full at >= 99.  The model: with write index w and read index r in
** 0..31, occupancy = (w - r) mod 32 and the ring is full at 31 entries (one
** slot kept free).  The two agree when r > 0 (both see w == r - 1), but for
** r == 0, w == 31 the ring is full and the function says it is not.
** In pt_cmd_callback() the q_cmd_count >= CMD_Q_LEN - 1 test runs first and
** usually covers the case, so this is a contract finding.
** Expected red? (w = 31, r = 0). */
#include "ptdma_harness.h"

static void test_queue_full (hegel_testcase *tc)
{
  shim_reset ();
  shim_mmio_pt = false;
  struct ae4_device *ae4 = shim_zalloc_aligned (sizeof (*ae4));
  struct pt_cmd_queue *cmd_q = &ae4->ae4cmd_q[0].cmd_q;
  ae4->pt.ver = AE4_DMA_VERSION;
  ae4->pt.dev = &shim_device;
  cmd_q->pt = &ae4->pt;
  cmd_q->reg_control = shim_regs + CMD_Q_STATUS_INCR;

  u32 w = (u32)hegel_draw_int (tc, 0, CMD_Q_LEN - 1);
  u32 r = (u32)hegel_draw_int (tc, 0, CMD_Q_LEN - 1);
  writel (w, cmd_q->reg_control + AE4_WR_IDX_OFF);
  writel (r, cmd_q->reg_control + AE4_RD_IDX_OFF);

  bool got = ae4_core_queue_full (cmd_q);
  u32 occupancy = (w + CMD_Q_LEN - r) % CMD_Q_LEN;
  bool want = occupancy >= CMD_Q_LEN - 1;
  HEGEL_ASSERT (got == want, "write idx %u, read idx %u (%u queued of %u): full=%d, want %d", w,
                r, occupancy, CMD_Q_LEN, got, want);
  free (ae4);
}

int main (void)
{
  hegel_run_test_n (test_queue_full, 1000);
  return 0;
}
