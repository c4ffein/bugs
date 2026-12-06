/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Model test: reset_control_reset / reset_control_rearm on a shared line
** (drivers/reset/core.c).
**
** Kernel-doc: "On a shared reset line the actual reset pulse is only
** triggered once for the lifetime of the reset_control instance: for all
** but the first caller this is a no-op", and rearm "allow[s] shared reset
** line to be re-triggered", balanced with reset.  The fake .reset fails
** 1 call in 4.
**
** Model: T = successful resets not yet rearmed, summed over consumers.
**   - a reset with T == 0 pulses the hardware once; it returns the .reset
**     result, and only a success counts (a failure leaves T at 0, so the
**     next caller pulses again);
**   - a reset with T > 0 returns 0 without touching the hardware;
**   - rearm (only by a consumer with an outstanding reset) returns 0 and
**     decrements T; the hardware is pulsed exactly once per 0 -> 1 of T;
**   - deassert / assert on the line while T > 0 is refused (-EINVAL,
**     with its WARN — documented misuse) and changes nothing;
**   - triggered_count == T; no other WARN. */

#include "reset_harness.h"

#define NC 3

typedef struct {
  struct h_rc rc;
  struct h_consumer cons[NC];
  struct reset_control * h[NC];
  int out[NC];        /* outstanding successful resets per consumer */
  int pulses;         /* expected hardware pulses */
} tr_state;

static int tr_total (const tr_state * s)
{
  int t = 0;
  for (int c = 0; c < NC; c++)
    t += s->out[c];
  return t;
}

static void * tr_setup (void)
{
  tr_state * s = calloc (1, sizeof *s);
  h_rc_init (&s->rc, "rc0", 1);
  s->rc.fail_reset = 4;
  h_rc_register (&s->rc);
  static const char * names[NC] = { "c0", "c1", "c2" };
  for (int c = 0; c < NC; c++) {
    h_consumer_init (&s->cons[c], names[c]);
    h_consumer_add (&s->cons[c], &s->rc, 0, NULL);
    s->h[c] = h_get (&s->cons[c], 0, RESET_CONTROL_SHARED);
    if (IS_ERR_OR_NULL (s->h[c]))
      hegel_health_fail ("shared get failed in setup");
  }
  return s;
}

static void tr_teardown (void * st)
{
  tr_state * s = st;
  h_tc = NULL;
  for (int c = 0; c < NC; c++)
    reset_control_put (s->h[c]);
  reset_controller_unregister (&s->rc.rcdev);
  free (s);
}

static void rule_reset (void * st, hegel_testcase * tc)
{
  tr_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1);
  int t = tr_total (s);
  int calls = s->rc.calls;
  int pulses = s->rc.n_reset[0];
  int r = reset_control_reset (s->h[c]);
  char msg[96];
  snprintf (msg, sizeof msg, "consumer %d reset (T=%d) -> %d", c, t, r);
  hegel_note (tc, msg);
  if (t == 0) {
    HEGEL_ASSERT (s->rc.calls == calls + 1, "first reset did not call .reset exactly once");
    if (r == 0) {
      HEGEL_ASSERT (s->rc.n_reset[0] == pulses + 1, "successful first reset did not pulse");
      s->out[c]++;
      s->pulses++;
    } else {
      HEGEL_ASSERT (r == -EIO, "failed reset returned %d, .reset said -EIO", r);
    }
  } else {
    HEGEL_ASSERT (r == 0, "a reset with the line already triggered returned %d", r);
    HEGEL_ASSERT (s->rc.calls == calls, "a reset with the line already triggered called .reset");
    s->out[c]++;
  }
}

static void rule_rearm (void * st, hegel_testcase * tc)
{
  tr_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1);
  hegel_assume (tc, s->out[c] > 0);
  int r = reset_control_rearm (s->h[c]);
  char msg[64];
  snprintf (msg, sizeof msg, "consumer %d rearm -> %d", c, r);
  hegel_note (tc, msg);
  HEGEL_ASSERT (r == 0, "balanced rearm returned %d", r);
  s->out[c]--;
}

static void rule_misuse (void * st, hegel_testcase * tc)
{
  tr_state * s = st;
  h_tc = tc;
  hegel_assume (tc, tr_total (s) > 0);
  int c = hegel_draw_int (tc, 0, NC - 1);
  bool deassert = hegel_draw_bool (tc);
  int calls = s->rc.calls;
  int dc = h_deassert_count (s->h[c]);
  int r = deassert ? reset_control_deassert (s->h[c]) : reset_control_assert (s->h[c]);
  HEGEL_ASSERT (r == -EINVAL, "%s on a triggered shared line returned %d",
                deassert ? "deassert" : "assert", r);
  HEGEL_ASSERT (s->rc.calls == calls && h_deassert_count (s->h[c]) == dc,
                "refused %s changed state", deassert ? "deassert" : "assert");
  HEGEL_ASSERT (shim_warns == 1, "refused %s: %d WARNs", deassert ? "deassert" : "assert",
                shim_warns);
  shim_warns = 0;
}

static void inv_trigger (const void * st, hegel_testcase * tc)
{
  (void) tc;
  const tr_state * s = st;
  HEGEL_ASSERT (h_triggered_count (s->h[0]) == tr_total (s), "triggered_count %d, model %d",
                h_triggered_count (s->h[0]), tr_total (s));
  HEGEL_ASSERT (s->rc.n_reset[0] == s->pulses, "%d hardware pulses, model %d",
                s->rc.n_reset[0], s->pulses);
  HEGEL_ASSERT (shim_warns == 0, "unexpected WARN at %s:%d", shim_last_warn_file,
                shim_last_warn_line);
}

int main (void)
{
  hegel_state_machine * sm = hegel_state_machine_new (tr_setup, tr_teardown);
  hegel_state_machine_add_rule (sm, "reset", rule_reset);
  hegel_state_machine_add_rule (sm, "rearm", rule_rearm);
  hegel_state_machine_add_rule (sm, "misuse", rule_misuse);
  hegel_state_machine_add_invariant (sm, "trigger", inv_trigger);
  hegel_state_machine_run_n (sm, 500);
  hegel_state_machine_free (sm);
  return 0;
}
