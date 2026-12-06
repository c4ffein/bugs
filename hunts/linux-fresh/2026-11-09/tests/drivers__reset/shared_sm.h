/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* State machine for shared reset lines (drivers/reset/core.c), used by
** test_reset_shared_model.c (SHARED_SM_FAILS 0) and
** test_reset_shared_deassert_fail.c (SHARED_SM_FAILS 1).
**
** NC consumers each hold a shared handle per line (reset_control_get
** with RESET_CONTROL_SHARED, which hands every consumer the same
** reset_control) and a shared array of all NL lines
** (fwnode_reset_control_array_get).  Each consumer only asserts what it
** has successfully deasserted (the documented usage).  The model keeps,
** per consumer and line, the balance b = successful deasserts - asserts.
**
** Properties:
**   P1 reset_control_deassert returning 0 means the line IS deasserted
**      ("After calling this function, the reset is guaranteed to be
**      deasserted"), whoever deasserted first;
**   P2 a line with a positive total balance is deasserted in hardware; a
**      line whose total balance went back to 0 is asserted again;
**   P3 the hardware sees one deassert per 0 -> 1 transition and one
**      assert per 1 -> 0 transition;
**   P4 status reports the hardware state; all consumers get the same
**      handle; valid usage never WARNs.
** With SHARED_SM_FAILS the fake controller's deassert fails 1 time in 3;
** a failed (single or array) deassert must leave nothing behind. */
#ifndef SHARED_SM_H
#define SHARED_SM_H

#include "reset_harness.h"

#define NC 3
#define NL 3

typedef struct {
  struct h_rc rc;
  struct h_consumer cons[NC];
  struct reset_control * h[NC][NL];
  struct reset_control * arr[NC];
  int b[NC][NL];
  int t01[NL], t10[NL];
  int ever[NL];
} sh_state;

static int sh_total (const sh_state * s, int l)
{
  int t = 0;
  for (int c = 0; c < NC; c++)
    t += s->b[c][l];
  return t;
}

static void * sh_setup (void)
{
  sh_state * s = calloc (1, sizeof *s);
  h_rc_init (&s->rc, "rc0", NL + 1);
  s->rc.fail_deassert = SHARED_SM_FAILS ? 3 : 0;
  h_rc_register (&s->rc);
  static const char * names[NC] = { "c0", "c1", "c2" };
  for (int c = 0; c < NC; c++) {
    h_consumer_init (&s->cons[c], names[c]);
    for (int l = 0; l < NL; l++)
      h_consumer_add (&s->cons[c], &s->rc, (unsigned) l, NULL);
    for (int l = 0; l < NL; l++) {
      s->h[c][l] = h_get (&s->cons[c], l, RESET_CONTROL_SHARED);
      if (IS_ERR_OR_NULL (s->h[c][l]))
        hegel_health_fail ("shared reset_control_get failed in setup");
    }
    s->arr[c] = fwnode_reset_control_array_get (&s->cons[c].fw, RESET_CONTROL_SHARED);
    if (IS_ERR_OR_NULL (s->arr[c]))
      hegel_health_fail ("shared array get failed in setup");
  }
  return s;
}

static void sh_teardown (void * st)
{
  sh_state * s = st;
  h_tc = NULL;
  for (int c = 0; c < NC; c++) {
    reset_control_put (s->arr[c]);
    for (int l = 0; l < NL; l++)
      reset_control_put (s->h[c][l]);
  }
  reset_controller_unregister (&s->rc.rcdev);
  free (s);
}

static void sh_after_success (sh_state * s, int c, int l, int delta)
{
  int before = sh_total (s, l);
  s->b[c][l] += delta;
  int after = sh_total (s, l);
  if (before == 0 && after == 1) s->t01[l]++;
  if (before == 1 && after == 0) s->t10[l]++;
  s->ever[l] = 1;
}

static void rule_deassert (void * st, hegel_testcase * tc)
{
  sh_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1), l = hegel_draw_int (tc, 0, NL - 1);
  int r = reset_control_deassert (s->h[c][l]);
  char msg[96];
  snprintf (msg, sizeof msg, "consumer %d deasserts line %d -> %d", c, l, r);
  hegel_note (tc, msg);
  if (!SHARED_SM_FAILS)
    HEGEL_ASSERT (r == 0, "deassert of a shared line failed (%d) with no hw failure", r);
  if (r == 0) {
    sh_after_success (s, c, l, +1);
    HEGEL_ASSERT (s->rc.line[l] == H_DEASSERTED,
                  "P1: reset_control_deassert returned 0 but line %d is still asserted", l);
  }
}

static void rule_assert (void * st, hegel_testcase * tc)
{
  sh_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1), l = hegel_draw_int (tc, 0, NL - 1);
  hegel_assume (tc, s->b[c][l] > 0);
  int r = reset_control_assert (s->h[c][l]);
  char msg[96];
  snprintf (msg, sizeof msg, "consumer %d asserts line %d -> %d", c, l, r);
  hegel_note (tc, msg);
  HEGEL_ASSERT (r == 0, "assert of a shared line this consumer deasserted failed (%d)", r);
  sh_after_success (s, c, l, -1);
}

static void rule_array_deassert (void * st, hegel_testcase * tc)
{
  sh_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1);
  int r = reset_control_deassert (s->arr[c]);
  char msg[96];
  snprintf (msg, sizeof msg, "consumer %d deasserts its array -> %d", c, r);
  hegel_note (tc, msg);
  if (!SHARED_SM_FAILS)
    HEGEL_ASSERT (r == 0, "array deassert failed (%d) with no hw failure", r);
  if (r == 0) {
    for (int l = 0; l < NL; l++) {
      sh_after_success (s, c, l, +1);
      HEGEL_ASSERT (s->rc.line[l] == H_DEASSERTED,
                    "P1: array deassert returned 0 but line %d is still asserted", l);
    }
  }
}

static void rule_array_assert (void * st, hegel_testcase * tc)
{
  sh_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1);
  for (int l = 0; l < NL; l++)
    hegel_assume (tc, s->b[c][l] > 0);
  int r = reset_control_assert (s->arr[c]);
  HEGEL_ASSERT (r == 0, "array assert failed (%d)", r);
  for (int l = 0; l < NL; l++)
    sh_after_success (s, c, l, -1);
}

static void rule_status (void * st, hegel_testcase * tc)
{
  sh_state * s = st;
  h_tc = tc;
  int c = hegel_draw_int (tc, 0, NC - 1), l = hegel_draw_int (tc, 0, NL - 1);
  int r = reset_control_status (s->h[c][l]);
  HEGEL_ASSERT (r == (s->rc.line[l] == H_ASSERTED),
                "P4: status of line %d = %d, hardware line %s", l, r,
                s->rc.line[l] == H_ASSERTED ? "asserted" : "deasserted");
  HEGEL_ASSERT (reset_control_status (s->arr[c]) == -EINVAL, "status of an array is not -EINVAL");
}

static void inv_shared (const void * st, hegel_testcase * tc)
{
  (void) tc;
  const sh_state * s = st;
  for (int l = 0; l < NL; l++) {
    int t = sh_total (s, l);
    for (int c = 1; c < NC; c++)
      HEGEL_ASSERT (s->h[c][l] == s->h[0][l], "P4: consumers got different shared handles");
    if (t > 0)
      HEGEL_ASSERT (s->rc.line[l] == H_DEASSERTED,
                    "P2: line %d has %d outstanding deasserts but is asserted", l, t);
    else if (s->ever[l])
      HEGEL_ASSERT (s->rc.line[l] == H_ASSERTED,
                    "P2: line %d has no outstanding deassert but is deasserted", l);
#if !SHARED_SM_FAILS
    HEGEL_ASSERT (s->rc.n_deassert[l] == s->t01[l], "P3: line %d: %d hw deasserts, %d 0->1",
                  l, s->rc.n_deassert[l], s->t01[l]);
    HEGEL_ASSERT (s->rc.n_assert[l] == s->t10[l], "P3: line %d: %d hw asserts, %d 1->0", l,
                  s->rc.n_assert[l], s->t10[l]);
    HEGEL_ASSERT (h_deassert_count (s->h[0][l]) == t, "line %d deassert_count %d, model %d", l,
                  h_deassert_count (s->h[0][l]), t);
#endif
  }
  HEGEL_ASSERT (shim_warns == 0, "P4: WARN at %s:%d on valid usage", shim_last_warn_file,
                shim_last_warn_line);
  HEGEL_ASSERT (s->rc.bad_id == 0, "ops called with an out-of-range id");
}

static void sh_run (uint64_t n)
{
  hegel_state_machine * sm = hegel_state_machine_new (sh_setup, sh_teardown);
  hegel_state_machine_add_rule (sm, "deassert", rule_deassert);
  hegel_state_machine_add_rule (sm, "assert", rule_assert);
  hegel_state_machine_add_rule (sm, "array_deassert", rule_array_deassert);
  hegel_state_machine_add_rule (sm, "array_assert", rule_array_assert);
  hegel_state_machine_add_rule (sm, "status", rule_status);
  hegel_state_machine_add_invariant (sm, "shared", inv_shared);
  hegel_state_machine_run_n (sm, n);
  hegel_state_machine_free (sm);
}

#endif /* SHARED_SM_H */
