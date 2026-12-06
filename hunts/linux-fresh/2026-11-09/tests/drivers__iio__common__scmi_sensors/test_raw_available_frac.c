/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* in_accel_raw_available with exponent - scale in [-9, -1]: the printed
** resolution must be the decimal resolution * 10^(exponent - scale).  The
** driver prints "%llu.%llu" of quotient and remainder, without zero-padding
** the remainder to |exponent - scale| digits, so 105 * 10^-2 prints as "1.5":
** expected red. */
#include "raw_avail_common.h"

static void test_raw_available_frac (hegel_testcase *tc)
{
  mock_reset (tc);
  int scale = hegel_draw_int (tc, -15, 15);
  int lo = scale - 9 < -16 ? -16 : scale - 9;
  int exponent = hegel_draw_int (tc, lo, scale - 1);
  u32 res = (u32) hegel_draw_u64 (tc, 0, (1u << 27) - 1);
  check_raw_available (tc, scale, exponent, res);
}

int main (void)
{
  hegel_run_test_n (test_raw_available_frac, 1000);
  return 0;
}
