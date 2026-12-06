/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (error paths): probes under allocation failure.  One drawn
** allocation (kzalloc / kstrdup / kmemdup / alloc_percpu /
** dma_alloc_coherent, counted from after module init) fails, and possibly
** the crypto registration or the wq enable.  Then:
**   - a probe either succeeds or returns < 0 with nothing half-bound
**     (bookkeeping equals the model; no list corruption, no double free);
**   - once faults stop, every wq can be probed and the wq table is sane;
**   - after unbinding everything, no allocation is left behind.
** No removes before the end, so no rebind-after-full-unbind (that is
** test_wq_lifecycle.c's). */
#include "iaa_harness.h"

static void test_probe_faults (hegel_testcase *tc)
{
  int nwq[H_MAX_DEV], maxw[H_MAX_DEV];
  int ndev, d, w, i, nops;
  long baseline;
  char note[160];

  h_tc = tc;
  h_draw_topology (tc, 8, 2);
  ndev = hegel_draw_int (tc, 1, 3);
  for (d = 0; d < ndev; d++) {
    nwq[d] = hegel_draw_int (tc, 1, 3);
    maxw[d] = 3;
  }
  h_platform (ndev, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  baseline = kshim_live_allocs;

  kshim_failable_calls = 0;
  kshim_fail_at = hegel_draw_int (tc, 0, 40);
  kshim_register_fail = hegel_draw_int (tc, 0, 3) == 0;
  kshim_enable_wq_fail = hegel_draw_int (tc, 0, 3) == 0;
  snprintf (note, sizeof note, "fail_at=%d register_fail=%d enable_fail=%d cpus=%d",
            kshim_fail_at, kshim_register_fail, kshim_enable_wq_fail, kshim_nr_possible);
  hegel_note (tc, note);

  nops = hegel_draw_int (tc, 1, 8);
  for (i = 0; i < nops; i++) {
    int ret;
    d = hegel_draw_int (tc, 0, ndev - 1);
    w = hegel_draw_int (tc, 0, h_devs[d].nwq - 1);
    if (h_devs[d].bound[w])
      continue;
    snprintf (note, sizeof note, "probe %d.%d (failable calls so far %ld)", d, w,
              kshim_failable_calls);
    hegel_note (tc, note);
    ret = h_probe (d, w);
    HEGEL_ASSERT (ret <= 0, "probe returned %d", ret);
    h_check_bookkeeping ();
    h_check_wq_table ();
  }

  /* faults off: everything must bind */
  kshim_fail_at = -1;
  kshim_register_fail = 0;
  kshim_enable_wq_fail = 0;
  for (d = 0; d < ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++)
      if (!h_devs[d].bound[w]) {
        int ret = h_probe (d, w);
        HEGEL_ASSERT (ret == 0, "probe of %d.%d after faults stopped failed with %d", d, w, ret);
      }
  h_check_bookkeeping ();
  h_check_wq_table ();

  for (d = 0; d < ndev; d++)
    for (w = 0; w < h_devs[d].nwq; w++)
      h_remove (d, w);
  h_check_bookkeeping ();
  HEGEL_ASSERT (kshim_live_allocs == baseline, "%ld allocations leaked by failed probes",
                kshim_live_allocs - baseline);
  HEGEL_ASSERT (kshim_live_coherent == 0, "%ld coherent DMA buffers leaked",
                kshim_live_coherent);
}

int main (void)
{
  h_run (test_probe_faults, 1000);
  return 0;
}
