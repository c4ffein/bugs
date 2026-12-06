/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Model test: temporarily exclusive reset controls in drivers/reset/core.c
** (reset_control_get_exclusive_released, reset_control_acquire / _release,
** and assert / deassert / reset / rearm / status on such handles).
**
** NC consumers each hold an EXCLUSIVE_RELEASED handle on each of NL lines
** (several released handles on one line are allowed).  The model tracks
** who has acquired what.  Properties:
**   - acquire returns -EBUSY iff another handle of the line is acquired,
**     else 0 (also when already acquired); at most one acquired per line;
**   - assert / deassert / reset / rearm on an acquired handle succeed and
**     reach the hardware; on a released handle they return -EPERM without
**     touching it (assert / deassert WARN, by design: counted, then reset);
**   - status reports the hardware line;
**   - put of a handle (acquired or not) lets the others acquire; a re-get
**     gives a released handle;
**   - an EXCLUSIVE (acquired) get on a line with handles returns -EBUSY;
**   - bulk_acquire of a consumer's handles (none acquired before) succeeds
**     iff every line is free, and on failure leaves them all released;
**   - no other WARN; kernel acquired flags == model. */

#include "reset_harness.h"

#define NC 3
#define NL 2

typedef struct {
  struct h_rc rc;
  struct h_consumer cons[NC];
  struct reset_control * h[NC][NL];
  bool acq[NC][NL];
} ex_state;

static void * ex_setup (void)
{
  ex_state * s = calloc (1, sizeof *s);
  h_rc_init (&s->rc, "rc0", NL);
  h_rc_register (&s->rc);
  static const char * names[NC] = { "c0", "c1", "c2" };
  for (int c = 0; c < NC; c++) {
    h_consumer_init (&s->cons[c], names[c]);
    for (int l = 0; l < NL; l++)
      h_consumer_add (&s->cons[c], &s->rc, (unsigned) l, NULL);
    for (int l = 0; l < NL; l++) {
      s->h[c][l] = h_get (&s->cons[c], l, RESET_CONTROL_EXCLUSIVE_RELEASED);
      if (IS_ERR_OR_NULL (s->h[c][l]))
        hegel_health_fail ("exclusive_released get failed in setup");
    }
  }
  return s;
}

static void ex_teardown (void * st)
{
  ex_state * s = st;
  h_tc = NULL;
  for (int c = 0; c < NC; c++)
    for (int l = 0; l < NL; l++)
      reset_control_put (s->h[c][l]);
  reset_controller_unregister (&s->rc.rcdev);
  free (s);
}

static int other_holder (const ex_state * s, int c, int l)
{
  for (int o = 0; o < NC; o++)
    if (o != c && s->acq[o][l])
      return o;
  return -1;
}

static void pick (hegel_testcase * tc, int * c, int * l)
{
  h_tc = tc;
  *c = hegel_draw_int (tc, 0, NC - 1);
  *l = hegel_draw_int (tc, 0, NL - 1);
}

static void note_op (hegel_testcase * tc, const char * op, int c, int l, int r)
{
  char msg[96];
  snprintf (msg, sizeof msg, "%s (consumer %d, line %d) -> %d", op, c, l, r);
  hegel_note (tc, msg);
}

static void rule_acquire (void * st, hegel_testcase * tc)
{
  ex_state * s = st;
  int c, l;
  pick (tc, &c, &l);
  int want = (!s->acq[c][l] && other_holder (s, c, l) >= 0) ? -EBUSY : 0;
  int r = reset_control_acquire (s->h[c][l]);
  note_op (tc, "acquire", c, l, r);
  HEGEL_ASSERT (r == want, "acquire returned %d, model says %d (holder %d)", r, want,
                other_holder (s, c, l));
  if (r == 0)
    s->acq[c][l] = true;
}

static void rule_release (void * st, hegel_testcase * tc)
{
  ex_state * s = st;
  int c, l;
  pick (tc, &c, &l);
  reset_control_release (s->h[c][l]);
  note_op (tc, "release", c, l, 0);
  s->acq[c][l] = false;
}

static void rule_line_op (void * st, hegel_testcase * tc)
{
  ex_state * s = st;
  int c, l;
  pick (tc, &c, &l);
  int op = hegel_draw_int (tc, 0, 3);
  int before = s->rc.line[l];
  int calls = s->rc.calls;
  int nreset = s->rc.n_reset[l];
  int r;
  static const char * names[] = { "assert", "deassert", "reset", "rearm" };
  switch (op) {
  case 0:  r = reset_control_assert (s->h[c][l]); break;
  case 1:  r = reset_control_deassert (s->h[c][l]); break;
  case 2:  r = reset_control_reset (s->h[c][l]); break;
  default: r = reset_control_rearm (s->h[c][l]); break;
  }
  note_op (tc, names[op], c, l, r);
  if (s->acq[c][l]) {
    HEGEL_ASSERT (r == 0, "%s on an acquired handle returned %d", names[op], r);
    if (op == 0) HEGEL_ASSERT (s->rc.line[l] == H_ASSERTED, "assert did not assert the line");
    if (op == 1) HEGEL_ASSERT (s->rc.line[l] == H_DEASSERTED, "deassert did not deassert");
    if (op == 2) HEGEL_ASSERT (s->rc.n_reset[l] == nreset + 1, "reset did not pulse once");
    if (op == 3) HEGEL_ASSERT (s->rc.calls == calls, "rearm of an exclusive handle called ops");
  } else {
    HEGEL_ASSERT (r == -EPERM, "%s on a released handle returned %d, not -EPERM", names[op], r);
    HEGEL_ASSERT (s->rc.calls == calls && s->rc.line[l] == before,
                  "%s on a released handle reached the hardware", names[op]);
    if (op <= 1) {
      HEGEL_ASSERT (shim_warns == 1, "%s on a released handle: %d WARNs, expected 1",
                    names[op], shim_warns);
      shim_warns = 0;
    }
  }
}

static void rule_status (void * st, hegel_testcase * tc)
{
  ex_state * s = st;
  int c, l;
  pick (tc, &c, &l);
  int r = reset_control_status (s->h[c][l]);
  HEGEL_ASSERT (r == (s->rc.line[l] == H_ASSERTED), "status %d, hw line %d", r, s->rc.line[l]);
}

static void rule_put_reget (void * st, hegel_testcase * tc)
{
  ex_state * s = st;
  int c, l;
  pick (tc, &c, &l);
  reset_control_put (s->h[c][l]);
  s->acq[c][l] = false;
  s->h[c][l] = h_get (&s->cons[c], l, RESET_CONTROL_EXCLUSIVE_RELEASED);
  note_op (tc, "put + get_exclusive_released", c, l, IS_ERR (s->h[c][l]) ? (int) PTR_ERR (s->h[c][l]) : 0);
  HEGEL_ASSERT (!IS_ERR_OR_NULL (s->h[c][l]), "re-get of a released exclusive handle failed");
  HEGEL_ASSERT (!s->h[c][l]->acquired, "a freshly got released handle is acquired");
}

static void rule_get_exclusive (void * st, hegel_testcase * tc)
{
  ex_state * s = st;
  int c, l;
  pick (tc, &c, &l);
  struct reset_control * r = h_get (&s->cons[c], l, RESET_CONTROL_EXCLUSIVE);
  note_op (tc, "get_exclusive", c, l, IS_ERR (r) ? (int) PTR_ERR (r) : 0);
  if (!IS_ERR_OR_NULL (r)) {
    reset_control_put (r);
    HEGEL_ASSERT (0, "exclusive get succeeded on a line other handles control");
  }
  HEGEL_ASSERT (PTR_ERR (r) == -EBUSY, "exclusive get on a held line: %ld, not -EBUSY",
                (long) PTR_ERR (r));
  shim_warns = 0;   /* the WARN_ON in __reset_control_get_internal is by design */
}

static void rule_bulk_acquire (void * st, hegel_testcase * tc)
{
  ex_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1);
  for (int l = 0; l < NL; l++)
    hegel_assume (tc, !s->acq[c][l]);
  struct reset_control_bulk_data bd[NL];
  int free_all = 1;
  for (int l = 0; l < NL; l++) {
    bd[l].id = NULL;
    bd[l].rstc = s->h[c][l];
    if (other_holder (s, c, l) >= 0)
      free_all = 0;
  }
  int r = reset_control_bulk_acquire (NL, bd);
  note_op (tc, "bulk_acquire", c, -1, r);
  if (free_all) {
    HEGEL_ASSERT (r == 0, "bulk_acquire with every line free returned %d", r);
    for (int l = 0; l < NL; l++)
      s->acq[c][l] = true;
  } else {
    HEGEL_ASSERT (r == -EBUSY, "bulk_acquire with a held line returned %d", r);
  }
}

static void rule_bulk_release (void * st, hegel_testcase * tc)
{
  ex_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1);
  struct reset_control_bulk_data bd[NL];
  for (int l = 0; l < NL; l++) {
    bd[l].id = NULL;
    bd[l].rstc = s->h[c][l];
  }
  reset_control_bulk_release (NL, bd);
  for (int l = 0; l < NL; l++)
    s->acq[c][l] = false;
}

static void inv_exclusive (const void * st, hegel_testcase * tc)
{
  (void) tc;
  const ex_state * s = st;
  for (int l = 0; l < NL; l++) {
    int n = 0;
    for (int c = 0; c < NC; c++) {
      HEGEL_ASSERT (s->h[c][l]->acquired == s->acq[c][l],
                    "handle (%d, %d) acquired=%d, model %d", c, l, s->h[c][l]->acquired,
                    s->acq[c][l]);
      n += s->h[c][l]->acquired;
    }
    HEGEL_ASSERT (n <= 1, "line %d has %d acquired handles", l, n);
  }
  HEGEL_ASSERT (shim_warns == 0, "unexpected WARN at %s:%d", shim_last_warn_file,
                shim_last_warn_line);
}

int main (void)
{
  hegel_state_machine * sm = hegel_state_machine_new (ex_setup, ex_teardown);
  hegel_state_machine_add_rule (sm, "acquire", rule_acquire);
  hegel_state_machine_add_rule (sm, "release", rule_release);
  hegel_state_machine_add_rule (sm, "line_op", rule_line_op);
  hegel_state_machine_add_rule (sm, "status", rule_status);
  hegel_state_machine_add_rule (sm, "put_reget", rule_put_reget);
  hegel_state_machine_add_rule (sm, "get_exclusive", rule_get_exclusive);
  hegel_state_machine_add_rule (sm, "bulk_acquire", rule_bulk_acquire);
  hegel_state_machine_add_rule (sm, "bulk_release", rule_bulk_release);
  hegel_state_machine_add_invariant (sm, "exclusive", inv_exclusive);
  hegel_state_machine_run_n (sm, 500);
  hegel_state_machine_free (sm);
  return 0;
}
