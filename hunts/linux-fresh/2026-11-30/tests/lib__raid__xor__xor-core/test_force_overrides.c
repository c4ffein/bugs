/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/raid/xor/xor-core.c  xor_force(), xor_register(),
**            xor_init(), calibrate_xor_blocks(), xor_gen() (built in)
** Property:  when arch_xor_init() calls xor_force() at least once, in any
**            interleaving with xor_register() calls: xor_init() returns 0
**            and xor_gen() is served by the template of the LAST xor_force()
**            call; the later calibrate_xor_blocks() initcall returns 0 and
**            changes nothing; no template is ever benchmarked and nothing
**            stays allocated
** Contract:  xor-core.c:62-69 ("Forcing an implementation will make the core
**            ignore any template registered using xor_register(), or any
**            previous implementation forced using xor_force()"); :108-109
**            and :153-162 (a forced template short-circuits both the
**            calibration and the temporary default); real hooks
**            that force: lib/raid/xor/x86/xor_arch.h (AVX, AVX-512),
**            s390/xor_arch.h, alpha/xor_arch.h, sparc/xor_arch.h
** Inputs:    0..6 distinct mock templates registered and 1..3 xor_force()
**            calls on any of the six (registered or not, repeats allowed),
**            interleaved in a drawn order; drawn benchmark times, so that a
**            registered template would win if calibration ran after all
** Would catch: xor_force() keeping the first forced template instead of the
**            last; calibration running (and overriding the forced choice)
**            because the forced check is missing from the initcall; a
**            registered template winning over a forced one
** Artifact risk: none known.  No architecture in the tree forces twice, or
**            both registers and forces, in one arch_xor_init(); the
**            kernel-doc of xor_force() defines both cases, so they are
**            drawn. */
#define XOR_TEST_ARCH_HOOK
#include "common.h"

static void test_force_overrides (hegel_testcase *tc)
{
  int first, second, ret;

  xor_shim_in_case = 1;
  xor_test_reset_mock ();
  xor_test_draw_ops (tc, 0, XOR_TEST_NTMPL, 1, XOR_TEST_MAX_FORCE);
  xor_test_draw_costs (tc, 1);
  xor_test_note_setup (tc);

  /* core_initcall */
  ret = xor_init ();
  HEGEL_ASSERT_EQ (ret, 0, "xor_init()");
  first = xor_test_probe ();
  HEGEL_ASSERT_EQ (first, xor_test_last_forced,
                   "after xor_init(): template serving xor_gen() vs last one forced");

  /* device-level initcall */
  ret = xor_test_late_initcall ();
  HEGEL_ASSERT_EQ (ret, 0, "calibrate_xor_blocks() with a forced template");
  second = xor_test_probe ();
  HEGEL_ASSERT_EQ (second, xor_test_last_forced,
                   "after the calibration initcall: template serving xor_gen() vs last one forced");

  /* The two probes above are the only template calls there have been. */
  HEGEL_ASSERT_EQ (xor_test_total_calls (), 2UL,
                   "templates were benchmarked although one was forced");
  HEGEL_ASSERT_EQ (xor_shim_live_allocs, 0L, "memory left allocated");
  HEGEL_ASSERT_EQ (xor_shim_preempt_depth, 0, "preempt_disable/enable not balanced");
}

int main (void)
{
  hegel_run_test_n (test_force_overrides, 1500);
  return 0;
}
