/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (quality, from rebalance_wq_table's comment: "spread available
** workqueues around to clients"): with every wq of identical devices bound,
** the number of cpus each device serves differs by at most one between
** any two devices.
**
** A spread property, not a safety one: a red here means one IAA instance
** takes the remainder cpus (cpus_per_iaa is computed from
** nr_nodes * (nr_cpus / nr_nodes), and cpus past nr_iaa * cpus_per_iaa
** fall back to the first device). */
#include "iaa_harness.h"

static void test_spread (hegel_testcase *tc)
{
  int nwq[H_MAX_DEV], maxw[H_MAX_DEV];
  int ndev, d, w, cpu, lo, hi;
  int load[H_MAX_DEV] = { 0 };
  char note[200];

  h_tc = tc;
  h_draw_topology (tc, 32, 4);
  ndev = hegel_draw_int (tc, 1, H_MAX_DEV);
  for (d = 0; d < ndev; d++) {
    nwq[d] = 1;
    maxw[d] = 1;
  }
  h_platform (ndev, nwq, maxw);
  HEGEL_ASSERT (h_module_init () == 0, "iaa_crypto_init_module failed");
  for (d = 0; d < ndev; d++)
    for (w = 0; w < nwq[d]; w++)
      HEGEL_ASSERT (h_probe (d, w) == 0, "probe of %d.%d failed", d, w);
  h_check_wq_table ();

  for_each_possible_cpu (cpu) {
    struct wq_table_entry *e = per_cpu_ptr (wq_table, cpu);
    int dd, ww;
    h_locate (e->wqs[0], &dd, &ww);
    load[dd]++;
  }
  lo = hi = load[0];
  for (d = 1; d < ndev; d++) {
    if (load[d] < lo) lo = load[d];
    if (load[d] > hi) hi = load[d];
  }
  snprintf (note, sizeof note, "cpus=%d nodes=%d (with cpus %u) ndev=%d cpus_per_iaa=%u "
            "loads=%d,%d,%d,%d", kshim_nr_possible, kshim_nr_online_nodes, nr_nodes, ndev,
            cpus_per_iaa, load[0], load[1], load[2], load[3]);
  hegel_note (tc, note);
  HEGEL_ASSERT (hi - lo <= 1, "device loads range %d..%d cpus", lo, hi);
}

int main (void)
{
  h_run (test_spread, 500);
  return 0;
}
