/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Contract: the bulk helpers of drivers/reset/core.c on exclusive lines,
** with the fake controller failing calls.
**
** Run 1 (bulk assert / deassert / reset; kernel-doc of each):
**   reset_control_bulk_assert:   "If an assertion fails, already asserted
**                                 resets are deasserted again";
**   reset_control_bulk_deassert: deasserts in reverse order; "If a
**                                 deassertion fails, already deasserted
**                                 resets are asserted again";
**   reset_control_bulk_reset:    resets in order, stops at the first error.
** NULL entries (optional resets that are absent) are no-ops.
**
** Run 2 (bulk acquire): reset_control_bulk_acquire on released handles,
** some of which the caller already acquired one by one, while another
** consumer holds one of the lines.  Acquiring is idempotent ("if
** (rstc->acquired) return 0"), so a failing bulk_acquire should leave
** every handle as it was.  Its rollback calls reset_control_release on
** every earlier entry, including those acquired before the call, which
** silently drops the caller's exclusive access.  Expected red? */

#include "reset_harness.h"

#define MAXN 6

struct bulk_fixture {
  struct h_rc rc;
  struct h_consumer cons, other;
  struct reset_control_bulk_data bd[MAXN];
  int line_of[MAXN];      /* -1 for a NULL entry */
  int n;
};

static void fixture_init (struct bulk_fixture * f, hegel_testcase * tc,
                          enum reset_control_flags fl)
{
  h_tc = tc;
  h_rc_init (&f->rc, "rc0", MAXN);
  h_rc_register (&f->rc);
  h_consumer_init (&f->cons, "consumer");
  h_consumer_init (&f->other, "other");
  f->n = hegel_draw_int (tc, 1, MAXN);
  for (int i = 0; i < f->n; i++) {
    h_consumer_add (&f->cons, &f->rc, (unsigned) i, NULL);
    h_consumer_add (&f->other, &f->rc, (unsigned) i, NULL);
  }
  for (int i = 0; i < f->n; i++) {
    f->bd[i].id = NULL;
    if (hegel_draw_int (tc, 0, 4) == 0) {
      f->bd[i].rstc = NULL;
      f->line_of[i] = -1;
    } else {
      f->bd[i].rstc = h_get (&f->cons, i, fl);
      f->line_of[i] = i;
      if (IS_ERR_OR_NULL (f->bd[i].rstc))
        hegel_health_fail ("exclusive get failed in fixture");
    }
  }
}

static void fixture_fini (struct bulk_fixture * f)
{
  h_tc = NULL;
  for (int i = 0; i < f->n; i++)
    reset_control_put (f->bd[i].rstc);
  reset_controller_unregister (&f->rc.rcdev);
}

static void test_bulk_ops (hegel_testcase * tc)
{
  struct bulk_fixture f;
  fixture_init (&f, tc, RESET_CONTROL_EXCLUSIVE);
  int op = hegel_draw_int (tc, 0, 2);
  char msg[128];
  /* starting hardware state: all deasserted for assert, asserted otherwise */
  for (int i = 0; i < f.n; i++)
    f.rc.line[i] = op == 0 ? H_DEASSERTED : H_ASSERTED;
  int before_resets[MAXN];
  for (int i = 0; i < f.n; i++)
    before_resets[i] = f.rc.n_reset[i];
  if (op == 0) f.rc.fail_assert = 3;
  if (op == 1) f.rc.fail_deassert = 3;
  if (op == 2) f.rc.fail_reset = 3;

  int r;
  switch (op) {
  case 0:  r = reset_control_bulk_assert (f.n, f.bd); break;
  case 1:  r = reset_control_bulk_deassert (f.n, f.bd); break;
  default: r = reset_control_bulk_reset (f.n, f.bd); break;
  }
  f.rc.fail_assert = f.rc.fail_deassert = f.rc.fail_reset = 0;
  snprintf (msg, sizeof msg, "bulk %s of %d entries -> %d (last ops call on line %d)",
            op == 0 ? "assert" : op == 1 ? "deassert" : "reset", f.n, r, f.rc.last_call_id);
  hegel_note (tc, msg);

  for (int i = 0; i < f.n; i++) {
    int l = f.line_of[i];
    if (l < 0) continue;
    if (op == 0) {
      int want = r == 0 ? H_ASSERTED : H_DEASSERTED;
      HEGEL_ASSERT (f.rc.line[l] == want, "bulk assert %s: line %d is %s", r ? "failed" : "ok",
                    l, f.rc.line[l] == H_ASSERTED ? "asserted" : "deasserted");
    } else if (op == 1) {
      int want = r == 0 ? H_DEASSERTED : H_ASSERTED;
      HEGEL_ASSERT (f.rc.line[l] == want, "bulk deassert %s: line %d is %s",
                    r ? "failed" : "ok", l,
                    f.rc.line[l] == H_ASSERTED ? "asserted" : "deasserted");
    }
  }
  if (op == 2) {
    /* pulses: every entry before the failing one, none after */
    int failed_at = -1;
    if (r != 0)
      failed_at = f.rc.last_call_id;
    for (int i = 0; i < f.n; i++) {
      int l = f.line_of[i];
      if (l < 0) continue;
      int pulsed = f.rc.n_reset[l] - before_resets[l];
      int want = (r == 0 || l < failed_at) ? 1 : 0;
      HEGEL_ASSERT (pulsed == want, "bulk reset (r=%d, failed at line %d): line %d pulsed %d times",
                    r, failed_at, l, pulsed);
    }
  }
  HEGEL_ASSERT (r == 0 || r == -EIO, "bulk op returned %d", r);
  HEGEL_ASSERT (shim_warns == 0, "WARN at %s:%d", shim_last_warn_file, shim_last_warn_line);
  HEGEL_ASSERT (f.rc.bad_id == 0, "ops got an out-of-range id");
  fixture_fini (&f);
}

static void test_bulk_acquire (hegel_testcase * tc)
{
  struct bulk_fixture f;
  fixture_init (&f, tc, RESET_CONTROL_EXCLUSIVE_RELEASED);
  bool pre[MAXN] = { false };
  char msg[128];
  /* the caller acquires some entries one by one first */
  for (int i = 0; i < f.n; i++) {
    if (f.bd[i].rstc && hegel_draw_bool (tc)) {
      HEGEL_ASSERT (reset_control_acquire (f.bd[i].rstc) == 0, "single acquire failed");
      pre[i] = true;
    }
  }
  /* another consumer may hold one line the caller has not acquired */
  struct reset_control * holder = NULL;
  int held = -1;
  if (hegel_draw_bool (tc)) {
    held = hegel_draw_int (tc, 0, f.n - 1);
    if (!pre[held]) {
      holder = h_get (&f.other, held, RESET_CONTROL_EXCLUSIVE_RELEASED);
      HEGEL_ASSERT (!IS_ERR_OR_NULL (holder), "holder get failed");
      HEGEL_ASSERT (reset_control_acquire (holder) == 0, "holder acquire failed");
    } else {
      held = -1;
    }
  }
  int r = reset_control_bulk_acquire (f.n, f.bd);
  snprintf (msg, sizeof msg, "bulk_acquire of %d entries, other holds line %d -> %d", f.n, held, r);
  hegel_note (tc, msg);
  bool conflict = held >= 0 && f.bd[held].rstc != NULL;
  if (!conflict) {
    HEGEL_ASSERT (r == 0, "bulk_acquire with no conflicting holder returned %d", r);
    for (int i = 0; i < f.n; i++)
      if (f.bd[i].rstc)
        HEGEL_ASSERT (f.bd[i].rstc->acquired, "entry %d not acquired after success", i);
  } else {
    HEGEL_ASSERT (r == -EBUSY, "bulk_acquire against a holder returned %d", r);
    for (int i = 0; i < f.n; i++) {
      if (!f.bd[i].rstc) continue;
      snprintf (msg, sizeof msg, "entry %d: acquired before %d, after %d", i, pre[i],
                f.bd[i].rstc->acquired);
      hegel_note (tc, msg);
      HEGEL_ASSERT (f.bd[i].rstc->acquired == pre[i],
                    "failed bulk_acquire changed entry %d: acquired %d -> %d", i, pre[i],
                    f.bd[i].rstc->acquired);
    }
  }
  reset_control_put (holder);
  fixture_fini (&f);
}

int main (void)
{
  int fail = 0;
  fail |= hegel_run_test_result_n (test_bulk_ops, 1000);
  fail |= hegel_run_test_result_n (test_bulk_acquire, 1000);
  return fail;
}
