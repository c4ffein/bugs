/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* scmi_iio_get_odr_val with a fine exponent, exp in [-13, -10] (interval
** still >= 1 ns): the reported frequency equals the 64-bit model.  The driver
** divides by int_pow(10, |exp|) through do_div(), whose divisor is a u32, so
** 10^10.. are truncated (10^10 -> 1410065408): expected red. */
#include "odr_get_common.h"

static void test_odr_get_fine_exp (hegel_testcase *tc)
{
  mock_reset (tc);
  int exp = hegel_draw_int (tc, -13, -10);
  u32 secs = (u32) hegel_draw_u64 (tc, pow10_u64[-exp - 9], 65535);
  check_get (tc, secs, exp);
}

int main (void)
{
  hegel_run_test_n (test_odr_get_fine_exp, 1000);
  return 0;
}
