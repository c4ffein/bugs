/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Arrays, counts and device_reset in drivers/reset/core.c:
** reset_control_get_count, fwnode_reset_control_array_get (+ its error
** unwinding), the array forms of assert / deassert / reset / acquire /
** release / status / put, and __device_reset.
**
** The consumer lists n resets (0..6) on drawn lines (repeats allowed).
** One allocation (shim_alloc_fail_at) or the module get may be made to
** fail.  Properties:
**   - reset_control_get_count == n, or -ENOENT when n == 0;
**   - array get: n == 0 gives NULL when optional, else -ENOENT; an
**     injected failure gives an error pointer; a repeated line with
**     EXCLUSIVE gives -EBUSY; any failure leaves no allocation and no
**     fwnode / device / module reference behind;
**   - on success: array deassert deasserts every listed line, assert
**     asserts them, reset pulses each element once (a line listed twice
**     with EXCLUSIVE_RELEASED: twice); status is -EINVAL; with
**     EXCLUSIVE_RELEASED, acquire fails with -EBUSY iff a line repeats
**     and then leaves every element released;
**   - after put, nothing is left;
**   - __device_reset pulses the first listed line once (optional: 0 when
**     nothing is listed, else -ENOENT) and leaks nothing. */

#include "reset_harness.h"

#define NL 4
#define MAXN 6

static void check_clean (struct h_rc * rc, struct h_consumer * c, const char * when)
{
  HEGEL_ASSERT (shim_live_allocs == 0, "%s: %d live allocations", when, shim_live_allocs);
  HEGEL_ASSERT (rc->fw.refs == 0 && c->fw.refs == 0, "%s: fwnode refs %d / %d", when,
                rc->fw.refs, c->fw.refs);
  HEGEL_ASSERT (rc->dev.refs == 0, "%s: device refs %d", when, rc->dev.refs);
  HEGEL_ASSERT (shim_module_refs == 0, "%s: module refs %d", when, shim_module_refs);
  HEGEL_ASSERT (shim_list_len (&rc->rcdev.reset_control_head) == 0,
                "%s: controller still lists %d controls", when,
                shim_list_len (&rc->rcdev.reset_control_head));
}

static void test_array (hegel_testcase * tc)
{
  h_tc = tc;
  struct h_rc rc;
  struct h_consumer c;
  h_rc_init (&rc, "rc0", NL);
  h_rc_register (&rc);
  h_consumer_init (&c, "consumer");
  int n = hegel_draw_int (tc, 0, MAXN);
  int line[MAXN];
  int listed[NL] = { 0 };
  bool repeat = false;
  for (int i = 0; i < n; i++) {
    line[i] = hegel_draw_int (tc, 0, NL - 1);
    if (listed[line[i]]++) repeat = true;
    h_consumer_add (&c, &rc, (unsigned) line[i], NULL);
  }
  int kind = hegel_draw_int (tc, 0, 2);
  bool optional = hegel_draw_bool (tc);
  enum reset_control_flags fl = kind == 0 ? RESET_CONTROL_SHARED
                              : kind == 1 ? RESET_CONTROL_EXCLUSIVE
                              : RESET_CONTROL_EXCLUSIVE_RELEASED;
  if (optional)
    fl = (enum reset_control_flags) (fl | RESET_CONTROL_FLAGS_BIT_OPTIONAL);
  int inject = hegel_draw_int (tc, 0, 3);   /* 0 none, 1 alloc, 2 module, 3 none */
  char msg[160];
  snprintf (msg, sizeof msg, "n=%d repeat=%d flags=%s inject=%d", n, repeat, h_flags_name (fl),
            inject);
  hegel_note (tc, msg);

  int cnt = reset_control_get_count (&c.dev);
  HEGEL_ASSERT (cnt == (n ? n : -ENOENT), "reset_control_get_count = %d for %d resets", cnt, n);

  shim_alloc_seq = 0;
  int fail_at = inject == 1 ? hegel_draw_int (tc, 0, n) : -1;
  shim_alloc_fail_at = fail_at;
  shim_module_get_ok = inject != 2;
  shim_warns = 0;
  struct reset_control * a = fwnode_reset_control_array_get (&c.fw, fl);
  shim_alloc_fail_at = -1;
  shim_module_get_ok = true;
  long err = IS_ERR (a) ? PTR_ERR (a) : 0;
  snprintf (msg, sizeof msg, "array get -> %s%ld", a ? "" : "NULL ", err);
  hegel_note (tc, msg);

  int distinct = 0;
  for (int l = 0; l < NL; l++) distinct += listed[l] > 0;
  /* allocations the get makes: the array, then one per new reset_control */
  int allocs = 1 + (kind == 0 ? distinct : n);
  bool alloc_fails = inject == 1 && n > 0 && fail_at < allocs;
  bool busy = kind == 1 && repeat;
  bool fails = n == 0 || alloc_fails || inject == 2 || busy;
  if (n == 0) {
    HEGEL_ASSERT (optional ? a == NULL : err == -ENOENT, "array get with no resets: %ld", err);
  } else if (!fails) {
    HEGEL_ASSERT (!IS_ERR_OR_NULL (a), "array get failed: %ld", err);
  } else {
    HEGEL_ASSERT (IS_ERR (a), "array get should have failed (inject %d, repeat %d)", inject,
                  repeat);
    if (alloc_fails && !busy) HEGEL_ASSERT (err == -ENOMEM, "alloc failure gave %ld", err);
    if (inject == 2) HEGEL_ASSERT (err == -ENODEV, "module get failure gave %ld", err);
    if (busy && !alloc_fails && inject != 2) HEGEL_ASSERT (err == -EBUSY, "repeated exclusive gave %ld", err);
    if (busy && alloc_fails) HEGEL_ASSERT (err == -EBUSY || err == -ENOMEM, "repeated exclusive + alloc failure gave %ld", err);
  }
  shim_warns = 0;   /* the repeated-EXCLUSIVE WARN is by design */

  if (!IS_ERR_OR_NULL (a)) {
    HEGEL_ASSERT (reset_control_status (a) == -EINVAL, "status of an array is not -EINVAL");
    int pulses[NL];
    for (int l = 0; l < NL; l++)
      pulses[l] = rc.n_reset[l];
    if (kind == 2) {
      int r = reset_control_acquire (a);
      HEGEL_ASSERT (r == (repeat ? -EBUSY : 0), "array acquire (repeat %d) -> %d", repeat, r);
      if (r != 0) {
        struct reset_control_array * arr = rstc_to_array (a);
        for (unsigned i = 0; i < arr->num_rstcs; i++)
          HEGEL_ASSERT (!arr->rstc[i]->acquired, "failed array acquire left element %u acquired",
                        i);
      }
    }
    bool usable = kind != 2 || !repeat;
    if (usable) {
      HEGEL_ASSERT (reset_control_deassert (a) == 0, "array deassert failed");
      for (int i = 0; i < n; i++)
        HEGEL_ASSERT (rc.line[line[i]] == H_DEASSERTED, "array deassert left line %d asserted",
                      line[i]);
      HEGEL_ASSERT (reset_control_assert (a) == 0, "array assert failed");
      for (int i = 0; i < n; i++)
        HEGEL_ASSERT (rc.line[line[i]] == H_ASSERTED, "array assert left line %d deasserted",
                      line[i]);
      if (kind != 0) {
        /* reset on exclusive arrays pulses every element (shared arrays
        ** were (de)asserted above, so reset is refused on them) */
        HEGEL_ASSERT (reset_control_reset (a) == 0, "array reset failed");
        for (int l = 0; l < NL; l++)
          HEGEL_ASSERT (rc.n_reset[l] - pulses[l] == listed[l],
                        "array reset pulsed line %d %d times, it is listed %d times", l,
                        rc.n_reset[l] - pulses[l], listed[l]);
      }
      if (kind == 2)
        reset_control_release (a);
    }
    HEGEL_ASSERT (shim_warns == 0, "WARN at %s:%d", shim_last_warn_file, shim_last_warn_line);
    reset_control_put (a);
  }
  check_clean (&rc, &c, "after the array is gone");

  /* __device_reset on the same consumer */
  int pulses0 = n ? rc.n_reset[line[0]] : 0;
  int r = __device_reset (&c.dev, optional);
  if (n == 0) {
    HEGEL_ASSERT (r == (optional ? 0 : -ENOENT), "__device_reset with no resets -> %d", r);
  } else {
    HEGEL_ASSERT (r == 0, "__device_reset -> %d", r);
    HEGEL_ASSERT (rc.n_reset[line[0]] == pulses0 + 1, "__device_reset did not pulse line %d once",
                  line[0]);
  }
  check_clean (&rc, &c, "after __device_reset");
  reset_controller_unregister (&rc.rcdev);
}

int main (void)
{
  hegel_run_test_n (test_array, 1000);
  return 0;
}
