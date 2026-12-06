/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Robustness: reading in_accel_sampling_frequency must not trap whatever
** sensor_config the platform reports.  A config with a zero update interval
** (secs == 0 -- e.g. a sensor never configured -- or a fine exponent that
** truncates the interval to 0 ns) makes convert_ns_to_freq divide by zero.
** Property: read_raw returns (an error, or a non-negative frequency).
** Expected red (SIGFPE). */
#include "scmi_harness.h"

static void test_odr_get_zero (hegel_testcase *tc)
{
  mock_reset (tc);
  struct scmi_sensor_info *info = harness_info (tc, false);
  struct iio_dev *d = harness_dev (info);
  u32 secs;
  int exp;
  if (HEGEL_DRAW_BOOL ()) {
    secs = 0;
    exp = hegel_draw_int (tc, -16, 15);
  } else {
    exp = hegel_draw_int (tc, -16, -10);
    u64 hi = pow10_u64[-exp - 9] - 1;
    if (hi > 65535) hi = 65535;
    secs = (u32) hegel_draw_u64 (tc, 0, hi);
  }
  mock_cfg = cfg_make (secs, exp, (u32) hegel_draw_int (tc, 0, 0x7FF));
  char msg[96];
  snprintf (msg, sizeof msg, "platform cfg=0x%08x secs=%u exp=%d", mock_cfg, secs, exp);
  hegel_note (tc, msg);
  int val = 0, val2 = 0;
  int ret = scmi_iio_read_raw (d, &harness_chan0, &val, &val2, IIO_CHAN_INFO_SAMP_FREQ);
  HEGEL_ASSERT (ret < 0 || (val >= 0 && val2 >= 0), "ret %d val %d val2 %d", ret, val, val2);
}

int main (void)
{
  hegel_run_test_n (test_odr_get_zero, 300);
  return 0;
}
