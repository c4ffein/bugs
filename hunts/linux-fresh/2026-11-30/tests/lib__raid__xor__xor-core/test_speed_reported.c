/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/raid/xor/xor-core.c  do_xor_speed() (through
**            calibrate_xor_blocks()), struct xor_block_template.speed
** Property:  after calibration, every registered template's `speed` is the
**            MB/s of its benchmark: (bytes of source it was asked to XOR
**            between the two clock reads) * 1000 / (ns between them), an
**            interval of 0 ns counting as 1 ns
**            Run 1: benchmark times any real machine can show (1 us..10 s).
**            Run 2: the same, plus a clock that does not advance during a
**                   benchmark (0 ns), the case the code clamps to 1 ns.
** Contract:  xor-core.c:95 ("bytes/ns == GB/s, multiply by 1000 to get MB/s
**            [not MiB/s]") and :98 (the value is logged as "%5d MB/sec");
**            :92 (`t = max(ktime_get_ns() - t, 1)`: a zero interval is an
**            expected input); the value decides the selection at :125
** Inputs:    1..6 distinct mock templates registered in a drawn order; per
**            template the time its benchmark takes on the scripted clock;
**            a drawn clock origin.  The model counts the bytes each template
**            was really called with (src_cnt * bytes per call) instead of
**            reusing the kernel's BENCH_SIZE * REPS * NR_SRCS, and divides
**            in 128 bits
** Would catch: a numerator that no longer matches the benchmark loop (REPS
**            or the source count changed in one place only); a speed stored
**            for the wrong template; a result that does not fit `int speed`
** Artifact risk: run 2 is expected red on v7.4-rc2 if the reading below is
**            right: with t clamped to 1 the quotient is 13107200000, which
**            does not fit the `int speed` field (it is stored as 222298112).
**            Reaching that in a kernel needs a clocksource coarser than the
**            whole benchmark (tick-based, with a fast CPU), so it is a
**            cosmetic finding at most: the log line is wrong; the selection
**            still prefers the template (see test_select_fastest.c).  Run 1
**            is the green part of the property; the two runs are separate
**            so that a red run 2 does not hide a regression in run 1. */
#define XOR_TEST_ARCH_HOOK
#include "common.h"

static int allow_zero_interval;

static void test_speed_reported (hegel_testcase *tc)
{
  int i, ret;

  xor_shim_in_case = 1;
  xor_test_reset_mock ();
  xor_test_draw_ops (tc, 1, XOR_TEST_NTMPL, 0, 0);
  xor_test_draw_costs (tc, allow_zero_interval);
  xor_shim_now = hegel_draw_u64 (tc, 0, UINT64_MAX / 4);    /* ns since boot */
  xor_test_note_setup (tc);

  ret = xor_init ();
  HEGEL_ASSERT_EQ (ret, 0, "xor_init()");
  ret = xor_test_late_initcall ();
  HEGEL_ASSERT_EQ (ret, 0, "calibrate_xor_blocks()");

  /* No xor_gen () call was made by the test: every template call counted so
  ** far was made by the benchmark. */
  for (i = 0; i < XOR_TEST_NTMPL; i++) {
    u64 want;

    if (!xor_test_registered[i])
      continue;
    HEGEL_ASSERT (xor_test_stat[i].calls > 0, "mock%d was registered but never benchmarked", i);
    want = xor_test_model_mbps (xor_test_stat[i].src_bytes, xor_test_cost[i]);
    /* Compared by value: a negative or truncated int is not the model's u64. */
    HEGEL_ASSERT_EQ (xor_test_tmpl[i].speed, want,
                     "speed of mock%d: %llu source bytes in %llu ns", i,
                     xor_test_stat[i].src_bytes, xor_test_cost[i]);
  }
}

int main (void)
{
  int rc = 0;

  allow_zero_interval = 0;
  printf ("run 1: benchmark times of 1 us..10 s\n");
  fflush (stdout);
  rc |= hegel_run_test_result_n (test_speed_reported, 1000);

  allow_zero_interval = 1;
  printf ("run 2: also a clock that does not advance during a benchmark\n");
  fflush (stdout);
  rc |= hegel_run_test_result_n (test_speed_reported, 1000);

  return rc;
}
