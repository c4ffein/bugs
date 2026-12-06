/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract of rebalance_wq_table: "given a cpu, it's easy to find
** the closest IAA instance ... spread available workqueues around"):
** after binding every wq of identical devices, in a drawn order, over a
** drawn cpu/node topology (uneven nodes, cpu ids interleaved across nodes,
** cpu-less nodes):
**   - every possible cpu has the full wq list of exactly one device;
**   - when there are at least as many cpus as devices, every device serves
**     at least one cpu (no IAA instance is left idle);
**   - wq_table_next_wq on a cpu cycles through its wqs: n consecutive calls
**     return each of its n wqs exactly once. */
#include "iaa_harness.h"

static void test_rebalance (hegel_testcase *tc)
{
  int nwq[H_MAX_DEV], maxw[H_MAX_DEV];
  int order[H_MAX_DEV * H_MAX_WQ][2];
  int ndev, d, w, i, n = 0, max_wqs, cpu;
  int load[H_MAX_DEV] = { 0 };
  char note[200];

  h_tc = tc;
  h_draw_topology (tc, 24, 4);
  ndev = hegel_draw_int (tc, 1, H_MAX_DEV);
  max_wqs = hegel_draw_int (tc, 1, 4);
  for (d = 0; d < ndev; d++) {
    nwq[d] = hegel_draw_int (tc, 1, max_wqs);
    maxw[d] = max_wqs;
    for (w = 0; w < nwq[d]; w++) {
      order[n][0] = d;
      order[n][1] = w;
      n++;
    }
  }
  /* drawn probe order: Fisher-Yates with drawn indices */
  for (i = n - 1; i > 0; i--) {
    int j = hegel_draw_int (tc, 0, i), t0 = order[i][0], t1 = order[i][1];
    order[i][0] = order[j][0];
    order[i][1] = order[j][1];
    order[j][0] = t0;
    order[j][1] = t1;
  }
  h_platform (ndev, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  snprintf (note, sizeof note, "cpus=%d nodes=%d ndev=%d wqs=%d nr_nodes(with cpus)=%u",
            kshim_nr_possible, kshim_nr_online_nodes, ndev, n, nr_nodes);
  hegel_note (tc, note);

  for (i = 0; i < n; i++) {
    int ret = h_probe (order[i][0], order[i][1]);
    HEGEL_ASSERT (ret == 0, "probe of %d.%d failed: %d", order[i][0], order[i][1], ret);
    h_check_bookkeeping ();
    h_check_wq_table ();
  }

  for_each_possible_cpu (cpu) {
    struct wq_table_entry *e = per_cpu_ptr (wq_table, cpu);
    struct iaa_wq *iw = idxd_wq_get_private (e->wqs[0]);
    int dd, ww, k, seen[H_MAX_WQ] = { 0 };
    h_locate (iw->wq, &dd, &ww);
    load[dd]++;
    for (k = 0; k < e->n_wqs; k++) {
      struct idxd_wq *got = wq_table_next_wq (cpu);
      int gd, gw;
      HEGEL_ASSERT (got != NULL, "cpu %d: wq_table_next_wq returned NULL", cpu);
      h_locate (got, &gd, &gw);
      HEGEL_ASSERT (gd == dd, "cpu %d: round robin left its device", cpu);
      seen[gw]++;
    }
    for (k = 0; k < h_devs[dd].nwq; k++)
      HEGEL_ASSERT (seen[k] == 1, "cpu %d: wq %d.%d returned %d times in one cycle",
                    cpu, dd, k, seen[k]);
  }
  if (kshim_nr_possible >= ndev)
    for (d = 0; d < ndev; d++) {
      snprintf (note, sizeof note, "device %d serves %d cpus", d, load[d]);
      hegel_note (tc, note);
      HEGEL_ASSERT (load[d] > 0, "device %d serves no cpu (%d cpus, %d devices)",
                    d, kshim_nr_possible, ndev);
    }
}

int main (void)
{
  h_run (test_rebalance, 1000);
  return 0;
}
