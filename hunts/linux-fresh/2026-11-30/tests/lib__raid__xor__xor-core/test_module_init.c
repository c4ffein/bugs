/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/raid/xor/xor-core.c compiled as a module (MODULE defined,
**            CONFIG_XOR_BLOCKS=m): xor_init(), which then calibrates itself,
**            xor_register(), xor_force(), xor_gen()
** Property:  xor_init() is the whole initialisation:
**            - a template was forced: returns 0, xor_gen() is served by the
**              last forced template, nothing is benchmarked;
**            - nothing forced, the benchmark buffer cannot be allocated:
**              returns -ENOMEM (the module load fails), no template ran;
**            - otherwise: returns 0, every registered template and no other
**              was benchmarked, and xor_gen() is served by a registered
**              template that none of them beat in MB/s;
**            and in every case nothing stays allocated and preemption is
**            balanced
** Contract:  xor-core.c:48-55 and :62-69 (kernel-doc of xor_register() and
**            xor_force()); :164-165 (as a module, xor_init() returns what
**            calibrate_xor_blocks() returns, so a failed calibration fails
**            the load instead of leaving a half-initialised module)
** Inputs:    either 1..6 registrations only, or 0..6 registrations with
**            1..3 forcings interleaved; drawn benchmark times (1 us..10 s,
**            ties, or a clock that did not tick); fail_at drawn before the
**            call: which kmalloc returns NULL (none, the first, the second)
** Would catch: the module path returning 0 after a failed calibration (the
**            module would load with a NULL static call and oops on the
**            first xor_gen()); the module path skipping calibration; any of
**            what the built-in tests catch, in the other #ifdef branch
** Artifact risk: overlaps test_select_fastest.c, test_force_overrides.c and
**            test_calibrate_enomem.c on purpose: those compile the built-in
**            branch of xor_init(), this one the MODULE branch. */
#define XOR_TEST_ARCH_HOOK
#define XOR_TEST_MODULE
#include "common.h"

static void test_module_init (hegel_testcase *tc)
{
  struct xor_test_counters pre;
  int  fail_at, injected, ret;
  char note[64];

  xor_shim_in_case = 1;
  xor_test_reset_mock ();
  if (hegel_draw_bool (tc))
    xor_test_draw_ops (tc, 0, XOR_TEST_NTMPL, 1, XOR_TEST_MAX_FORCE);
  else
    xor_test_draw_ops (tc, 1, XOR_TEST_NTMPL, 0, 0);
  xor_test_draw_costs (tc, 1);
  fail_at = hegel_draw_int (tc, -1, 1);       /* -1: no allocation fails */
  xor_test_note_setup (tc);
  snprintf (note, sizeof (note), "fail_at=%d", fail_at);
  hegel_note (tc, note);

  xor_test_counters_get (&pre);               /* all zero: nothing ran yet */
  xor_shim_fail_at = fail_at;
  ret = xor_init ();                          /* module_init */
  injected = fail_at >= 0 && xor_shim_alloc_calls > fail_at;
  xor_shim_fail_at = -1;

  if (xor_test_last_forced >= 0) {
    HEGEL_ASSERT_EQ (ret, 0, "xor_init() with a forced template");
    HEGEL_ASSERT_EQ (xor_test_total_calls (), 0UL,
                     "templates were benchmarked although one was forced");
    HEGEL_ASSERT_EQ (xor_test_probe (), xor_test_last_forced,
                     "template serving xor_gen() vs last one forced");
  } else if (injected) {
    HEGEL_ASSERT_EQ (ret, -ENOMEM, "xor_init() after a failed allocation");
    HEGEL_ASSERT_EQ (xor_test_total_calls (), 0UL,
                     "templates ran although the benchmark buffer was not allocated");
  } else {
    HEGEL_ASSERT_EQ (ret, 0, "xor_init()");
    xor_test_check_calibrated (&pre);
  }
  HEGEL_ASSERT_EQ (xor_test_arch_init_calls, 1, "arch_xor_init() calls");
  HEGEL_ASSERT_EQ (xor_shim_live_allocs, 0L, "allocations still live after xor_init()");
  HEGEL_ASSERT_EQ (xor_shim_preempt_depth, 0, "preempt_disable/enable not balanced");
}

int main (void)
{
  hegel_run_test_n (test_module_init, 1500);
  return 0;
}
