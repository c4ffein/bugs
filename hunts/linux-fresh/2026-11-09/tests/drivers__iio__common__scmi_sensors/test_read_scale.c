/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* in_accel_scale for |scale| <= 9 reports exactly 10^scale, and uses the
** channel's own axis.  Green control. */
#include "read_scale_common.h"

static void test_read_scale (hegel_testcase *tc)
{
  mock_reset (tc);
  check_scale (tc, hegel_draw_int (tc, -9, 9));
}

int main (void)
{
  hegel_run_test_n (test_read_scale, 500);
  return 0;
}
