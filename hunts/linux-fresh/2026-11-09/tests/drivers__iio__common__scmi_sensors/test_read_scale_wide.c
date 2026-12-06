/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* in_accel_scale for |scale| in 10..16 (the protocol's 5-bit signed scale
** reaches -16..15): the driver stores int_pow(10, |scale|) (a u64) in an int,
** so 10^10 and up are truncated (10^10 -> 1410065408) and the reported scale
** is wrong.  Property as test_read_scale.  Expected red: the value cannot be
** represented as IIO_VAL_INT / IIO_VAL_FRACTIONAL of ints at all, so a fix
** would need another IIO value type (or a rejection at probe). */
#include "read_scale_common.h"

static void test_read_scale_wide (hegel_testcase *tc)
{
  mock_reset (tc);
  int s = hegel_draw_int (tc, 10, 16);
  if (HEGEL_DRAW_BOOL ()) s = -s;
  if (s == 16) s = 15;
  check_scale (tc, s);
}

int main (void)
{
  hegel_run_test_n (test_read_scale_wide, 200);
  return 0;
}
