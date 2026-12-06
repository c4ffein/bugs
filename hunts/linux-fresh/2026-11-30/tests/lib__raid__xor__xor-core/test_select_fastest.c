/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/raid/xor/xor-core.c  xor_register(), xor_init(),
**            calibrate_xor_blocks(), do_xor_speed(), xor_gen() (built in)
** Property:  for an architecture that only xor_register()s templates (one to
**            six, any order):
**            (a) xor_init() returns 0, benchmarks nothing, and leaves
**                xor_gen() served by one of the registered templates;
**            (b) calibrate_xor_blocks() then returns 0, benchmarks every
**                registered template and no other, and leaves xor_gen()
**                served by a registered template that no other registered
**                one beat in MB/s (bytes it was asked to XOR per ns, x1000);
**            (c) the benchmark only calls a template with arguments
**                xor_gen() documents as valid (checked by the mock
**                templates), frees its buffer and re-enables preemption;
**            (d) xor_gen() passes its four arguments unchanged to exactly
**                one template, once
** Contract:  xor-core.c:48-55 ("Registered implementations will be measured
**            by a trivial benchmark, and the fastest one is chosen");
**            :167-171 and :183-186 (built in: a registered template serves
**            as the default until calibration, which must not run that
**            early); :19-33 (what an implementation may assume of its
**            arguments); real hooks: lib/raid/xor/{arm64,powerpc,riscv,
**            loongarch,arm}/xor_arch.h register 2 to 6 templates
** Inputs:    1..6 distinct mock templates registered in a drawn order; per
**            template, the time its benchmark takes on the clock: 1 us..10 s
**            (13 TB/s down to 1 MB/s), a tie with its neighbour, or exactly
**            0 (a clock that did not tick, the case xor-core.c:92 clamps);
**            a drawn clock origin
** Would catch: picking the slowest or the first/last registered instead of
**            the fastest; comparing against a stale `fastest`; skipping the
**            list head or tail; benchmarking in xor_init() when built in; a
**            leaked benchmark buffer; a benchmark call with a misaligned or
**            overlapping buffer
** Artifact risk: time is the shim's scripted clock, so "fastest" is what the
**            clock says, as in the kernel.  Times of 1..58 ns next to a
**            0 ns template are not drawn: nothing can XOR 13 MB that fast,
**            and there the int truncation of `speed` (see
**            test_speed_reported.c) would also flip the choice. */
#define XOR_TEST_ARCH_HOOK
#include "common.h"

static void test_select_fastest (hegel_testcase *tc)
{
  struct xor_test_counters pre;
  int early, ret;

  xor_shim_in_case = 1;
  xor_test_reset_mock ();
  xor_test_draw_ops (tc, 1, XOR_TEST_NTMPL, 0, 0);
  xor_test_draw_costs (tc, 1);
  xor_shim_now = hegel_draw_u64 (tc, 0, UINT64_MAX / 4);    /* ns since boot */
  xor_test_note_setup (tc);

  /* core_initcall */
  ret = xor_init ();
  HEGEL_ASSERT_EQ (ret, 0, "xor_init()");
  HEGEL_ASSERT_EQ (xor_test_arch_init_calls, 1, "arch_xor_init() calls");
  HEGEL_ASSERT_EQ (xor_test_total_calls (), 0UL,
                   "xor_init() ran templates although calibration is a later initcall");

  /* In between, md is already up: xor_gen () must work. */
  early = xor_test_probe ();
  HEGEL_ASSERT (xor_test_registered[early],
                "before calibration xor_gen() runs mock%d, which was never registered", early);

  /* device-level initcall */
  xor_test_counters_get (&pre);
  ret = xor_test_late_initcall ();
  HEGEL_ASSERT_EQ (ret, 0, "calibrate_xor_blocks()");
  HEGEL_ASSERT_EQ (xor_shim_live_allocs, 0L, "calibration leaked its benchmark buffer");
  HEGEL_ASSERT_EQ (xor_shim_preempt_depth, 0, "preempt_disable/enable not balanced");

  xor_test_check_calibrated (&pre);

  /* Still the same choice on a second call: the selection is state, not a
  ** side effect of the first dispatch. */
  HEGEL_ASSERT_EQ (xor_test_probe (), xor_test_probe (), "two xor_gen() calls, two templates");
}

int main (void)
{
  hegel_run_test_n (test_select_fastest, 1500);
  return 0;
}
