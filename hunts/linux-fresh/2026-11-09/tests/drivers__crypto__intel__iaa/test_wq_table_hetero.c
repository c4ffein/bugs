/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (boundary): devices whose max_wqs differ (a platform mixing IAA
** generations, or a device reporting a smaller WQCAP) bind without a WARN
** and every cpu still gets its device's whole wq list.
**
** The per-cpu table is sized once, by the max_wqs of the device whose wq
** probes first (alloc_wq_table (wq->idxd->max_wqs)), and wq_table_add
** WARNs when a cpu's list would exceed it.  Low severity if real platforms
** never mix max_wqs; the WARN fails the test through the shim. */
#include "iaa_harness.h"

static void test_hetero (hegel_testcase *tc)
{
  int nwq[H_MAX_DEV], maxw[H_MAX_DEV];
  int ndev, d, w, first;
  char note[160];

  h_tc = tc;
  h_draw_topology (tc, 8, 2);
  ndev = hegel_draw_int (tc, 2, 3);
  for (d = 0; d < ndev; d++) {
    maxw[d] = hegel_draw_int (tc, 1, H_MAX_WQ);
    nwq[d] = hegel_draw_int (tc, 1, maxw[d]);
  }
  h_platform (ndev, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  first = hegel_draw_int (tc, 0, ndev - 1);
  snprintf (note, sizeof note, "first device %d; max_wqs/nwq: %d/%d %d/%d %d/%d", first,
            maxw[0], nwq[0], maxw[1], nwq[1], ndev > 2 ? maxw[2] : 0, ndev > 2 ? nwq[2] : 0);
  hegel_note (tc, note);

  for (w = 0; w < nwq[first]; w++)
    HEGEL_ASSERT (h_probe (first, w) == 0, "probe of %d.%d failed", first, w);
  for (d = 0; d < ndev; d++)
    if (d != first)
      for (w = 0; w < nwq[d]; w++)
        HEGEL_ASSERT (h_probe (d, w) == 0, "probe of %d.%d failed", d, w);
  h_check_bookkeeping ();
  h_check_wq_table ();
}

int main (void)
{
  h_run (test_hetero, 500);
  return 0;
}
