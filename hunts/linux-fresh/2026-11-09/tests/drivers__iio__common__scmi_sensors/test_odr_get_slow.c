/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* scmi_iio_get_odr_val + convert_ns_to_freq for slow sensors: an update
** interval of 2^32 ns (~4.29 s) or more, exp in [-4, 5] (no u64 overflow).
** Property: the reported frequency equals the 64-bit model.  convert_ns_to_freq
** passes the u64 interval_ns as the divisor of do_div(), which is a u32:
** expected red (e.g. a 5 s interval reads back as 1 Hz). */
#include "odr_get_common.h"

static void test_odr_get_slow (hegel_testcase *tc)
{
  mock_reset (tc);
  int exp = hegel_draw_int (tc, -4, 5);
  u64 p = pow10_u64[exp + 9];
  u64 lo = (4294967296ULL + p - 1) / p;
  if (lo < 1) lo = 1;
  u32 secs = (u32) hegel_draw_u64 (tc, lo, 65535);
  check_get (tc, secs, exp);
}

int main (void)
{
  hegel_run_test_n (test_odr_get_slow, 1000);
  return 0;
}
