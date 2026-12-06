/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/raid/xor/xor-core.c  calibrate_xor_blocks() error path,
**            xor_init(), xor_gen() (built in)
** Property:  if the benchmark buffer cannot be allocated,
**            calibrate_xor_blocks() returns -ENOMEM, runs no template,
**            leaks nothing, and xor_gen() keeps being served by the same
**            registered template as before the call (the temporary default
**            xor_init() installed); if the allocation succeeds it returns 0,
**            the buffer is freed, and the fastest registered template is
**            selected
** Contract:  xor-core.c:111-115 (the -ENOMEM return); :167-171 ("Pick the
**            first template as the temporary default until calibration
**            happens"): md registers before the calibration initcall
**            (:183-186), so a calibration that fails must leave xor_gen()
**            working
** Inputs:    1..6 distinct mock templates registered in a drawn order, drawn
**            benchmark times; fail_at, drawn before the code runs: which
**            kmalloc of the initcall returns NULL (none, the first, or one
**            the code never reaches)
** Would catch: a failure path that clears or changes the static call; a
**            benchmark started before the NULL check; a buffer leaked on a
**            path added later; a positive or zero return on failure
** Artifact risk: the shim's kmalloc fails exactly the chosen call; in the
**            kernel a 20 KiB GFP_KERNEL allocation at boot practically
**            never fails, so this path is otherwise untested. */
#define XOR_TEST_ARCH_HOOK
#include "common.h"

static void test_calibrate_enomem (hegel_testcase *tc)
{
  struct xor_test_counters pre;
  unsigned long calls_before;
  long          allocs_before;
  int           fail_at, injected, before, after, ret;
  char          note[64];

  xor_shim_in_case = 1;
  xor_test_reset_mock ();
  xor_test_draw_ops (tc, 1, XOR_TEST_NTMPL, 0, 0);
  xor_test_draw_costs (tc, 1);
  fail_at = hegel_draw_int (tc, -1, 2);       /* -1: no allocation fails */
  xor_test_note_setup (tc);
  snprintf (note, sizeof (note), "fail_at=%d", fail_at);
  hegel_note (tc, note);

  /* core_initcall */
  ret = xor_init ();
  HEGEL_ASSERT_EQ (ret, 0, "xor_init()");
  before = xor_test_probe ();
  HEGEL_ASSERT (xor_test_registered[before],
                "before calibration xor_gen() runs mock%d, which was never registered", before);

  /* device-level initcall, with the fail_at-th allocation from here failing */
  xor_test_counters_get (&pre);
  calls_before = xor_test_total_calls ();
  allocs_before = xor_shim_alloc_calls;
  if (fail_at >= 0)
    xor_shim_fail_at = allocs_before + fail_at;
  ret = xor_test_late_initcall ();
  injected = fail_at >= 0 && xor_shim_alloc_calls - allocs_before > fail_at;
  xor_shim_fail_at = -1;

  if (injected) {
    HEGEL_ASSERT_EQ (ret, -ENOMEM, "calibrate_xor_blocks() after a failed allocation");
    HEGEL_ASSERT_EQ (xor_test_total_calls (), calls_before,
                     "templates ran although the benchmark buffer was not allocated");
    after = xor_test_probe ();
    HEGEL_ASSERT_EQ (after, before,
                     "template serving xor_gen() after a failed calibration vs before it");
  } else {
    HEGEL_ASSERT_EQ (ret, 0, "calibrate_xor_blocks()");
    xor_test_check_calibrated (&pre);
  }
  HEGEL_ASSERT_EQ (xor_shim_live_allocs, 0L, "allocations still live after the initcall");
  HEGEL_ASSERT_EQ (xor_shim_preempt_depth, 0, "preempt_disable/enable not balanced");
}

int main (void)
{
  hegel_run_test_n (test_calibrate_enomem, 1500);
  return 0;
}
