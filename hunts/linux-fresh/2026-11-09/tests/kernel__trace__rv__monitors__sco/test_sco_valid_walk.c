/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract test: no false positives, exactly one true positive.
**
** With the monitor enabled, fire one start event (sched_set_state or
** schedule_exit, which only starts monitoring), then a random walk that
** follows only edges of sco.dot.  Properties:
**   - no reaction and no error trace during the walk;
**   - one event trace per walk step, and the CPU ends in the walk's
**     final state;
**   - then one event the model forbids in that state produces exactly one
**     reaction naming that event and state, and resets the CPU's monitor
**     (monitoring off, initial state);
**   - after the reset, the next non-start event (schedule_entry) is
**     ignored, and a start event re-arms without a reaction. */
#include "sco_harness.h"

static void test_sco_valid_walk (hegel_testcase * tc)
{
  char note[128];
  int cpu = hegel_draw_int (tc, 0, SHIM_NR_CPUS - 1);
  HEGEL_ASSERT (core_enable () == 0, "enable failed");

  int start_ev = hegel_draw_bool (tc) ? REF_EXIT : REF_SET_STATE;
  k_fire (cpu, start_ev, true, 0);
  HEGEL_ASSERT (da_mon_sco[cpu].monitoring, "start event %s did not start monitoring",
                ref_event_name[start_ev]);
  HEGEL_ASSERT (shim_ev_count == 0 && shim_reactions == 0,
                "start event was processed, not skipped");

  int st = REF_THREAD;
  int len = hegel_draw_int (tc, 0, 100);
  for (int i = 0; i < len; i++) {
    int ok[REF_NEVENTS], n = 0;
    for (int e = 0; e < REF_NEVENTS; e++)
      if (ref_next[st][e] >= 0) ok[n++] = e;
    int ev = ok[hegel_draw_int (tc, 0, n - 1)];
    k_fire (cpu, ev, true, hegel_draw_int (tc, 0, 1));
    st = ref_next[st][ev];
    HEGEL_ASSERT (shim_reactions == 0, "step %d: reaction on valid event %s: %s", i,
                  ref_event_name[ev], shim_last_react);
    HEGEL_ASSERT (shim_ev_count == i + 1, "step %d: %d event traces", i, shim_ev_count);
    HEGEL_ASSERT (strcmp (k_state_name (cpu), ref_state_name[st]) == 0,
                  "step %d: state %s, walk at %s", i, k_state_name (cpu),
                  ref_state_name[st]);
  }
  HEGEL_ASSERT (shim_err_count == 0, "%d error traces on a valid walk", shim_err_count);

  /* One forbidden event. */
  int bad[REF_NEVENTS], nb = 0;
  for (int e = 0; e < REF_NEVENTS; e++)
    if (ref_next[st][e] < 0) bad[nb++] = e;
  if (nb == 0)
    return;
  int bev = bad[hegel_draw_int (tc, 0, nb - 1)];
  snprintf (note, sizeof note, "walk of %d ends in %s; firing %s", len, ref_state_name[st],
            ref_event_name[bev]);
  hegel_note (tc, note);
  k_fire (cpu, bev, true, 0);
  HEGEL_ASSERT (shim_reactions == 1, "%d reactions on one violation", shim_reactions);
  char want[256];
  snprintf (want, sizeof want, "rv: monitor sco does not allow event %s on state %s\n",
            ref_event_name[bev], ref_state_name[st]);
  HEGEL_ASSERT (strcmp (shim_last_react, want) == 0, "reaction '%s', expected '%s'",
                shim_last_react, want);
  HEGEL_ASSERT (!da_mon_sco[cpu].monitoring, "monitor still monitoring after violation");
  HEGEL_ASSERT (strcmp (k_state_name (cpu), ref_state_name[REF_THREAD]) == 0,
                "state after violation reset: %s", k_state_name (cpu));

  /* Not monitoring: schedule_entry ignored, start event re-arms. */
  int traces = shim_ev_count;
  k_fire (cpu, REF_ENTRY, true, 0);
  HEGEL_ASSERT (shim_ev_count == traces && shim_reactions == 1 && !da_mon_sco[cpu].monitoring,
                "schedule_entry was processed while not monitoring");
  k_fire (cpu, REF_SET_STATE, true, 0);
  HEGEL_ASSERT (da_mon_sco[cpu].monitoring && shim_reactions == 1 && shim_ev_count == traces,
                "sched_set_state did not just re-arm the monitor");

  /* Other CPUs untouched throughout. */
  for (int c = 0; c < SHIM_NR_CPUS; c++)
    if (c != cpu)
      HEGEL_ASSERT (!da_mon_sco[c].monitoring && da_mon_sco[c].curr_state == 0,
                    "cpu %d touched by events on cpu %d", c, cpu);
}

int main (void)
{
  hegel_run_test_n (test_sco_valid_walk, 1000);
  return 0;
}
