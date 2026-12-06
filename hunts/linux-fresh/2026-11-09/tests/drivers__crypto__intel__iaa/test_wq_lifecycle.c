/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (model): any sequence of wq probe / remove (the idxd bus binding
** and unbinding the "crypto" sub-driver) keeps the driver's bookkeeping
** equal to a model of what is bound, keeps a usable per-cpu wq table, and
** every probe of an enabled IAX wq with the right driver name succeeds -
** including a re-bind after every wq was unbound.  When everything is
** unbound at the end, nothing the probes allocated is left.
**
** Devices are identical (same max_wqs), as on real platforms. */
#include "iaa_harness.h"

static void test_lifecycle (hegel_testcase *tc)
{
  int nwq[H_MAX_DEV], maxw[H_MAX_DEV];
  int ndev, d, w, i, nops, max_wqs;
  long baseline;
  char note[160];

  h_tc = tc;
  h_draw_topology (tc, 16, 4);
  ndev = hegel_draw_int (tc, 1, 3);
  max_wqs = hegel_draw_int (tc, 1, 4);
  for (d = 0; d < ndev; d++) {
    nwq[d] = hegel_draw_int (tc, 1, max_wqs);
    maxw[d] = max_wqs;
  }
  h_platform (ndev, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  baseline = kshim_live_allocs;
  snprintf (note, sizeof note, "cpus=%d nodes=%d ndev=%d max_wqs=%d",
            kshim_nr_possible, kshim_nr_online_nodes, ndev, max_wqs);
  hegel_note (tc, note);

  nops = hegel_draw_int (tc, 1, 30);
  for (i = 0; i < nops; i++) {
    int op;
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    op = hegel_draw_int (tc, 0, 2);
    d = hegel_draw_int (tc, 0, ndev - 1);
    w = hegel_draw_int (tc, 0, h_devs[d].nwq - 1);
    if (op <= 1 && !h_devs[d].bound[w]) {
      int ret;
      snprintf (note, sizeof note, "probe %d.%d", d, w);
      hegel_note (tc, note);
      ret = h_probe (d, w);
      HEGEL_ASSERT (ret == 0, "probe of wq %d.%d failed with %d (bound now: %d)",
                    d, w, ret, h_bound_count ());
    } else if (op <= 1) {
      snprintf (note, sizeof note, "remove %d.%d", d, w);
      hegel_note (tc, note);
      h_remove (d, w);
    } else if (iaa_crypto_enabled) {
      int cpu = hegel_draw_int (tc, 0, kshim_nr_possible - 1);
      int dd, ww;
      struct idxd_wq *got = wq_table_next_wq (cpu);
      HEGEL_ASSERT (got != NULL, "cpu %d: no wq while enabled", cpu);
      h_locate (got, &dd, &ww);
      HEGEL_ASSERT (dd >= 0 && h_devs[dd].bound[ww], "cpu %d got an unbound wq", cpu);
    }
    hegel_stop_span (tc, 0);
    h_check_bookkeeping ();
    h_check_wq_table ();
  }

  for (d = 0; d < ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++)
      if (h_devs[d].bound[w])
        h_remove (d, w);
  h_check_bookkeeping ();
  HEGEL_ASSERT (nr_iaa == 0, "nr_iaa %u after removing everything", nr_iaa);
  HEGEL_ASSERT (kshim_live_allocs == baseline, "%ld allocations left after unbinding all",
                kshim_live_allocs - baseline);
  HEGEL_ASSERT (kshim_live_coherent == 0, "%ld coherent DMA buffers left", kshim_live_coherent);
}

int main (void)
{
  h_run (test_lifecycle, 1000);
  return 0;
}
