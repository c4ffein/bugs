/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* scmi_iio_get_odr_val + convert_ns_to_freq: for a platform update interval
** secs * 10^exp s with exp in [-9, 0] and an interval below 2^32 ns
** (~4.29 s), the reported frequency equals 1e9/interval_ns as Hz + uHz,
** both truncated (64-bit model).  Green control. */
#include "odr_get_common.h"

static void test_odr_get_model (hegel_testcase *tc)
{
  mock_reset (tc);
  int exp = hegel_draw_int (tc, -9, 0);
  u64 cap = 4294967295ULL / pow10_u64[exp + 9];
  if (cap > 65535) cap = 65535;
  u32 secs = (u32) hegel_draw_u64 (tc, 1, cap);
  check_get (tc, secs, exp);
}

int main (void)
{
  hegel_run_test_n (test_odr_get_model, 1000);
  return 0;
}
