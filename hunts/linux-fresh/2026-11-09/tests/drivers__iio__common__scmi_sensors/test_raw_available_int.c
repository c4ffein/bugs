/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* in_accel_raw_available with exponent >= scale: the printed resolution is
** exactly resolution * 10^(exponent - scale) (drawn so it fits a u64), and
** min/max are the axis range.  Also: an axis without extended attributes
** prints nothing (returns 0).  Green control. */
#include "raw_avail_common.h"

static void test_raw_available_int (hegel_testcase *tc)
{
  mock_reset (tc);
  if (hegel_draw_int (tc, 0, 9) == 0) {
    struct scmi_sensor_info *info = harness_info (tc, false);
    struct iio_dev *d = harness_dev (info);
    char *buf = hegel_alloc (tc, KSHIM_PAGE_SIZE);
    HEGEL_ASSERT (scmi_iio_get_raw_available (d, 0, &harness_chan0, buf) == 0,
                  "no extended attrs, yet something printed");
    return;
  }
  int scale = hegel_draw_int (tc, -16, 15);
  int exponent = hegel_draw_int (tc, scale, 15);
  int k = exponent - scale;
  u64 cap = (1u << 27) - 1;
  if (k > 19) cap = 0;
  else if (pow10_u64[k] > 0 && cap > UINT64_MAX / pow10_u64[k]) cap = UINT64_MAX / pow10_u64[k];
  u32 res = (u32) hegel_draw_u64 (tc, 0, cap);
  check_raw_available (tc, scale, exponent, res);
}

int main (void)
{
  hegel_run_test_n (test_raw_available_int, 1000);
  return 0;
}
