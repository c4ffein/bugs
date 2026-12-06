/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract test for da_event()'s retry loop (include/rv/da_monitor.h):
** "Retry in case there is a race between getting and setting the next
** state, warn and reset the monitor if it runs out of retries."
**
** The shim's try_cmpxchg lets the test play a concurrent writer: before
** each compare it may store a drawn (valid) state into the monitor.  For
** one event on a monitoring CPU in a drawn state, properties:
**   - the monitor's state is always a valid state afterwards;
**   - on success (no reaction, no retries error) the event was applied to
**     the latest value in memory: final == next(latest, event), and the
**     event trace names that transition;
**   - a reaction names a state the monitor really held, and the event is
**     invalid in it; the monitor is then reset;
**   - when every one of the MAX_DA_RETRY_RACING_EVENTS attempts loses the
**     race, exactly one retries error and one pr_warn are emitted, no
**     reaction, and the monitor is reset (not left half-updated). */
#include "sco_harness.h"

#define PLAN_MAX 8
static int plan[PLAN_MAX];
static int plan_pos;

static int race_hook (unsigned int * ptr)
{
  (void) ptr;
  if (plan_pos < PLAN_MAX)
    return plan[plan_pos++];
  plan_pos++;
  return -1;
}

static void test_sco_race_retry (hegel_testcase * tc)
{
  char note[160];
  int cpu = hegel_draw_int (tc, 0, SHIM_NR_CPUS - 1);
  int s0 = hegel_draw_int (tc, 0, REF_NSTATES - 1);
  int ev = hegel_draw_int (tc, 0, REF_NEVENTS - 1);

  HEGEL_ASSERT (core_enable () == 0, "enable failed");
  k_fire (cpu, REF_SET_STATE, true, 0);          /* start monitoring */
  if (s0 == REF_SCHED)
    k_fire (cpu, REF_ENTRY, true, 0);
  HEGEL_ASSERT (da_mon_sco[cpu].monitoring &&
                strcmp (k_state_name (cpu), ref_state_name[s0]) == 0,
                "setup did not reach %s", ref_state_name[s0]);
  int ev_before = shim_ev_count;

  for (int i = 0; i < PLAN_MAX; i++)
    plan[i] = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, REF_NSTATES - 1) : -1;
  snprintf (note, sizeof note, "cpu %d in %s, event %s, writes %d %d %d %d", cpu,
            ref_state_name[s0], ref_event_name[ev], plan[0], plan[1], plan[2], plan[3]);
  hegel_note (tc, note);

  /* Expected outcome, from the documented semantics. */
  int mem = s0, cur = s0, outcome = 0 /* 1 ok, 2 react, 3 retries */, from = -1, to = -1;
  for (int i = 0; i < MAX_DA_RETRY_RACING_EVENTS && !outcome; i++) {
    int n = ref_next[cur][ev];
    if (n < 0) { outcome = 2; from = cur; break; }
    if (plan[i] >= 0) mem = plan[i];
    if (mem == cur) { outcome = 1; from = cur; to = n; mem = n; }
    else cur = mem;
  }
  if (!outcome) outcome = 3;

  plan_pos = 0;
  shim_race_hook = race_hook;
  k_fire (cpu, ev, true, 0);
  shim_race_hook = NULL;

  unsigned int fin = da_mon_sco[cpu].curr_state;
  HEGEL_ASSERT (fin < (unsigned int) STATE_MAX, "state left at invalid value %u", fin);

  if (outcome == 1) {
    HEGEL_ASSERT (shim_reactions == 0 && shim_retry_err_count == 0,
                  "expected success: reactions=%d retries=%d", shim_reactions,
                  shim_retry_err_count);
    HEGEL_ASSERT (da_mon_sco[cpu].monitoring, "monitor reset after a successful event");
    HEGEL_ASSERT (strcmp (k_state_name (cpu), ref_state_name[to]) == 0,
                  "applied to stale state: final %s, expected %s", k_state_name (cpu),
                  ref_state_name[to]);
    HEGEL_ASSERT (shim_ev_count == ev_before + 1 &&
                  strcmp (shim_last_ev_state, ref_state_name[from]) == 0 &&
                  strcmp (shim_last_ev_next, ref_state_name[to]) == 0,
                  "event trace (%s -> %s), expected (%s -> %s)", shim_last_ev_state,
                  shim_last_ev_next, ref_state_name[from], ref_state_name[to]);
  } else if (outcome == 2) {
    HEGEL_ASSERT (shim_reactions == 1 && shim_retry_err_count == 0,
                  "expected one reaction: reactions=%d retries=%d", shim_reactions,
                  shim_retry_err_count);
    char want[256];
    snprintf (want, sizeof want, "rv: monitor sco does not allow event %s on state %s\n",
              ref_event_name[ev], ref_state_name[from]);
    HEGEL_ASSERT (strcmp (shim_last_react, want) == 0, "reaction '%s', expected '%s'",
                  shim_last_react, want);
    HEGEL_ASSERT (!da_mon_sco[cpu].monitoring && fin == 0, "monitor not reset after reaction");
  } else {
    HEGEL_ASSERT (shim_reactions == 0, "reaction on retries exhaustion: %s", shim_last_react);
    HEGEL_ASSERT (shim_retry_err_count == 1, "%d retries errors", shim_retry_err_count);
    HEGEL_ASSERT (shim_pr_warn_count == 1, "%d pr_warn", shim_pr_warn_count);
    HEGEL_ASSERT (!da_mon_sco[cpu].monitoring && fin == 0,
                  "monitor not reset after retries exhaustion");
    HEGEL_ASSERT (shim_ev_count == ev_before, "event traced although every attempt lost");
  }
}

int main (void)
{
  hegel_run_test_n (test_sco_race_retry, 1000);
  return 0;
}
