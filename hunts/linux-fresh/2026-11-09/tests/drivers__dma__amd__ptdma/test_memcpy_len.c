/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Boundary: device_prep_dma_memcpy() takes a size_t length.
**
** pt_prep_dma_memcpy(size_t len) passes it to pt_create_desc(..., unsigned
** int len, ...), which keeps it in desc->len and pt_engine->src_len, and the
** hardware descriptor's length field is a u32.  A length of 2^32 or more is
** silently cut to len mod 2^32 (0 for exactly 4 GiB); the driver sets no
** maximum segment size and the dmaengine core does not check one for memcpy.
** Property: for any len in 1..2^34, prep either refuses (NULL) or the
** descriptor the hardware runs has length == len.
** Expected red? (len >= 2^32; in-tree clients copy far less, so this is a
** contract / robustness finding). */
#include "ptdma_harness.h"

static void test_memcpy_len (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  struct dma_chan *chan = pt_chan (pt);
  u64 len = HEGEL_DRAW_BOOL () ? hegel_draw_u64 (tc, 1ULL << 32, 1ULL << 34)
                               : hegel_draw_u64 (tc, 1, UINT32_MAX);
  char msg[64];
  snprintf (msg, sizeof (msg), "len %llu", (unsigned long long)len);
  hegel_note (tc, msg);

  struct dma_async_tx_descriptor *tx = pt->dma_dev.device_prep_dma_memcpy (
    chan, 0x0000200000000000ULL, 0x0000100000000000ULL, (size_t)len,
    DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
  if (tx) {
    tx->tx_submit (tx);
    pt->dma_dev.device_issue_pending (chan);
    HEGEL_ASSERT (hw_cmds_total == 1, "descriptor did not reach the hardware");
    HEGEL_ASSERT ((u64)hw_last.length == len,
                  "memcpy of %llu bytes became a hardware copy of %u bytes",
                  (unsigned long long)len, hw_last.length);
    hw_complete (0, false);
  }
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_memcpy_len, 300);
  return 0;
}
