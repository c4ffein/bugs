/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Round trip through the PT command ring: what device_prep_dma_memcpy()
** was asked for is what the hardware reads.
**
** For a run of memcpy transfers (each issued, taken by the hardware and
** completed before the next, which is how the driver serialises them), with
** 48-bit source/destination addresses (the device's DMA mask) and lengths
** up to 2^32 - 1, every descriptor the hardware takes from the ring must
** carry dw0 == CMD_DESC_DW0_VAL, length == len, src/dst low 32 bits and high
** 16 bits == the addresses; the tail register always points inside the ring
** (qbase_dma + qidx * 32, qidx wrapping at CMD_Q_LEN) and exactly one new
** descriptor appears per transfer.  The run is long enough to wrap the
** 32-entry ring several times.  Expected green. */
#include "ptdma_harness.h"

static void test_ring_desc (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  struct dma_chan *chan = pt_chan (pt);
  int n = hegel_draw_int (tc, 1, 100);
  char msg[160];

  for (int k = 0; k < n; k++) {
    u64 src = hegel_draw_u64 (tc, 0, DMA_BIT_MASK (48));
    u64 dst = hegel_draw_u64 (tc, 0, DMA_BIT_MASK (48));
    size_t len = (size_t)hegel_draw_u64 (tc, 1, UINT32_MAX);
    snprintf (msg, sizeof (msg), "#%d src 0x%llx dst 0x%llx len %zu", k, (unsigned long long)src,
              (unsigned long long)dst, len);
    hegel_note (tc, msg);

    struct dma_async_tx_descriptor *tx =
      pt->dma_dev.device_prep_dma_memcpy (chan, dst, src, len, DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
    HEGEL_ASSERT (tx != NULL, "prep #%d failed", k);
    dma_cookie_t cookie = tx->tx_submit (tx);
    HEGEL_ASSERT (cookie >= DMA_MIN_COOKIE, "submit #%d returned cookie %d", k, cookie);
    int before = hw_cmds_total;
    pt->dma_dev.device_issue_pending (chan);
    HEGEL_ASSERT (hw_cmds_total == before + 1, "#%d: %d descriptors reached the hardware", k,
                  hw_cmds_total - before);

    struct ptdma_desc *d = &hw_last;
    HEGEL_ASSERT (d->dw0 == CMD_DESC_DW0_VAL, "#%d dw0 0x%x", k, d->dw0);
    HEGEL_ASSERT (d->length == len, "#%d length %u, want %zu", k, d->length, len);
    HEGEL_ASSERT (d->src_lo == lower_32_bits (src) && d->dw3.src_hi == (upper_32_bits (src) & 0xffff),
                  "#%d src lo 0x%x hi 0x%x", k, d->src_lo, d->dw3.src_hi);
    HEGEL_ASSERT (d->dst_lo == lower_32_bits (dst) && d->dw5.dst_hi == (upper_32_bits (dst) & 0xffff),
                  "#%d dst lo 0x%x hi 0x%x", k, d->dst_lo, d->dw5.dst_hi);
    u32 tail = QREG (CMD_Q_TAIL_LO_BASE);
    HEGEL_ASSERT (tail == lower_32_bits (pt->cmd_q.qbase_dma + pt->cmd_q.qidx * Q_DESC_SIZE),
                  "#%d tail 0x%x for qidx %u", k, tail, pt->cmd_q.qidx);
    HEGEL_ASSERT (pt->cmd_q.qidx == (unsigned int)(k + 1) % CMD_Q_LEN, "#%d qidx %u", k,
                  pt->cmd_q.qidx);
    HEGEL_ASSERT (QREG (CMD_Q_CONTROL_BASE) & CMD_Q_RUN, "#%d queue not running", k);

    HEGEL_ASSERT (hw_complete (0, false) != -2, "nothing in flight");
    enum dma_status st = pt->dma_dev.device_tx_status (chan, cookie, NULL);
    HEGEL_ASSERT (st == DMA_COMPLETE, "#%d status %d after completion", k, st);
    HEGEL_ASSERT (pt->dma_desc_cache->live == 0, "#%d: %ld descriptors still allocated", k,
                  pt->dma_desc_cache->live);
  }
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_ring_desc, 400);
  return 0;
}
