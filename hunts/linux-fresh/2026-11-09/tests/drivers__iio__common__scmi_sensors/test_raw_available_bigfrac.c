/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* in_accel_raw_available with exponent - scale in [-31, -10] (both are
** 5-bit signed protocol fields, so this is reachable): the printed resolution
** must be resolution * 10^(exponent - scale).  The driver divides by
** int_pow(10, 10..31) through do_div(), whose divisor is a u32 (10^10 becomes
** 1410065408): expected red, independently of the zero-padding bug that
** test_raw_available_frac covers (resolution 0 hides the padding, and so do
** values whose remainder already has all its digits). */
#include "raw_avail_common.h"

static void test_raw_available_bigfrac (hegel_testcase *tc)
{
  mock_reset (tc);
  int scale = hegel_draw_int (tc, -6, 15);
  int exponent = hegel_draw_int (tc, -16, scale - 10);
  u32 res = (u32) hegel_draw_u64 (tc, 1, (1u << 27) - 1);
  check_raw_available (tc, scale, exponent, res);
}

int main (void)
{
  hegel_run_test_n (test_raw_available_bigfrac, 1000);
  return 0;
}
