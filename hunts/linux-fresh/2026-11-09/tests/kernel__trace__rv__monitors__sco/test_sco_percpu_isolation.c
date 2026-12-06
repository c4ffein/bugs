/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Metamorphic test: per-CPU monitors are independent (RV_MON_PER_CPU).
**
** A drawn interleaving of events over all CPUs is run on the real
** monitor; then the monitor is cycled through the rv core (disable +
** enable, which must reset every online CPU), and each CPU's own
** subsequence is replayed alone, CPU after CPU.  Properties:
**   - after disable + enable every CPU is back to not-monitoring /
**     initial state;
**   - per CPU, the final monitoring flag, the final state and the number
**     of reactions raised on that CPU are the same in the interleaved run
**     and in the solo replay (no state leaks between CPUs). */
#include "sco_harness.h"

#define MAXEV 120

static void test_sco_percpu_isolation (hegel_testcase * tc)
{
  int n = hegel_draw_int (tc, 0, MAXEV);
  int * cpus = hegel_alloc (tc, sizeof (int) * (n + 1));
  int * evs = hegel_alloc (tc, sizeof (int) * (n + 1));
  for (int i = 0; i < n; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    cpus[i] = hegel_draw_int (tc, 0, SHIM_NR_CPUS - 1);
    evs[i] = hegel_draw_int (tc, 0, REF_NEVENTS - 1);
    hegel_stop_span (tc, 0);
  }

  HEGEL_ASSERT (core_enable () == 0, "enable failed");
  for (int i = 0; i < n; i++)
    k_fire (cpus[i], evs[i], true, 0);

  bool mon_a[SHIM_NR_CPUS];
  unsigned int st_a[SHIM_NR_CPUS];
  int react_a[SHIM_NR_CPUS];
  for (int c = 0; c < SHIM_NR_CPUS; c++) {
    mon_a[c] = da_mon_sco[c].monitoring;
    st_a[c] = da_mon_sco[c].curr_state;
    react_a[c] = shim_reactions_cpu[c];
    shim_reactions_cpu[c] = 0;
  }

  core_disable ();
  HEGEL_ASSERT (core_enable () == 0, "re-enable failed");
  for (int c = 0; c < SHIM_NR_CPUS; c++)
    HEGEL_ASSERT (!da_mon_sco[c].monitoring && da_mon_sco[c].curr_state == 0,
                  "cpu %d not reset by disable+enable (monitoring=%d state=%u)", c,
                  (int) da_mon_sco[c].monitoring, da_mon_sco[c].curr_state);

  for (int c = 0; c < SHIM_NR_CPUS; c++)
    for (int i = 0; i < n; i++)
      if (cpus[i] == c)
        k_fire (c, evs[i], true, 0);

  for (int c = 0; c < SHIM_NR_CPUS; c++) {
    HEGEL_ASSERT (da_mon_sco[c].monitoring == mon_a[c] && da_mon_sco[c].curr_state == st_a[c],
                  "cpu %d: interleaved (mon=%d st=%u) vs solo (mon=%d st=%u)", c,
                  (int) mon_a[c], st_a[c], (int) da_mon_sco[c].monitoring,
                  da_mon_sco[c].curr_state);
    HEGEL_ASSERT (shim_reactions_cpu[c] == react_a[c],
                  "cpu %d: %d reactions interleaved, %d solo", c, react_a[c],
                  shim_reactions_cpu[c]);
  }
}

int main (void)
{
  hegel_run_test_n (test_sco_percpu_isolation, 1000);
  return 0;
}
