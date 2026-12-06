/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract test: re-enabling the monitor starts every CPU afresh, also a
** CPU that was offline while the monitor was disabled or reset.
**
** da_monitor_init() is documented as "initialize all CPUs' monitor" and
** rv core resets monitors on enable, on reset and on monitoring_on
** "forcing a re-sync" (kernel/trace/rv/rv.c), but the per-CPU
** __da_monitor_reset_all() walks cpu_online_mask only.  The test drives a
** CPU into a drawn state with a valid walk, takes it offline, applies a
** drawn non-empty sequence of re-sync operations (disable+enable, reset,
** monitoring off+on), brings the CPU back and fires a drawn event that is
** valid from the initial state (a fresh monitor must not react to it).
** Properties, after the CPU is back:
**   - every other (online) CPU was re-synced (not monitoring);
**   - on the returning CPU, the first event valid from the initial state
**     raises no reaction (a stale scheduling_context would).
** Expected red if offline CPUs keep the pre-disable state; whether a real
** CPU can be offlined in scheduling_context is a separate question (see
** the module wiki). */
#include "sco_harness.h"

static void test_sco_hotplug_reenable (hegel_testcase * tc)
{
  char note[160];
  int cpu = hegel_draw_int (tc, 0, SHIM_NR_CPUS - 1);
  HEGEL_ASSERT (core_enable () == 0, "enable failed");

  /* Valid walk on `cpu` (starts monitoring first). */
  k_fire (cpu, REF_SET_STATE, true, 0);
  int st = REF_THREAD;
  int len = hegel_draw_int (tc, 0, 10);
  for (int i = 0; i < len; i++) {
    int ok[REF_NEVENTS], n = 0;
    for (int e = 0; e < REF_NEVENTS; e++)
      if (ref_next[st][e] >= 0) ok[n++] = e;
    int ev = ok[hegel_draw_int (tc, 0, n - 1)];
    k_fire (cpu, ev, true, 0);
    st = ref_next[st][ev];
  }
  HEGEL_ASSERT (shim_reactions == 0, "reaction during a valid walk");

  shim_cpu_online[cpu] = false;
  int nops = hegel_draw_int (tc, 1, 4);
  for (int i = 0; i < nops; i++) {
    int op = hegel_draw_int (tc, 0, 2);
    if (op == 0) { core_disable (); HEGEL_ASSERT (core_enable () == 0, "re-enable failed"); }
    else if (op == 1) core_reset ();
    else { core_monitoring_off (); core_monitoring_on (); }
  }
  shim_cpu_online[cpu] = true;

  int ev0 = hegel_draw_int (tc, 0, REF_NEVENTS - 1);
  if (ref_next[REF_THREAD][ev0] < 0)
    ev0 = REF_SET_STATE;
  snprintf (note, sizeof note, "cpu %d offlined in %s after %d steps, %d re-sync ops, then %s",
            cpu, ref_state_name[st], len, nops, ref_event_name[ev0]);
  hegel_note (tc, note);

  for (int c = 0; c < SHIM_NR_CPUS; c++)
    if (c != cpu)
      HEGEL_ASSERT (!da_mon_sco[c].monitoring, "online cpu %d not re-synced", c);
  /* (Keeping monitoring=1 in the initial state is harmless: it behaves
  ** like a fresh start.  Only a stale non-initial state is observable.) */
  snprintf (note, sizeof note, "cpu %d after re-sync: monitoring=%d state=%s", cpu,
            (int) da_mon_sco[cpu].monitoring, k_state_name (cpu));
  hegel_note (tc, note);
  k_fire (cpu, ev0, true, 0);
  HEGEL_ASSERT (shim_reactions == 0, "false reaction after re-online: %s", shim_last_react);
}

int main (void)
{
  hegel_run_test_n (test_sco_hotplug_reenable, 500);
  return 0;
}
