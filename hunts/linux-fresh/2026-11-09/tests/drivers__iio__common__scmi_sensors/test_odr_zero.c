/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Writing "0" (or "0.000000") to in_accel_sampling_frequency reaches
** scmi_iio_write_raw(val=0, val2=0): uHz = 0, and set_odr_val divides by it
** (do_div(sec, uHz)).  Property: a zero frequency is rejected with an error
** and nothing is sent to the platform -- it must not trap.  Expected red
** (SIGFPE).  The IIO core passes the parsed value through unchecked
** (industrialio-core.c iio_write_channel_info). */
#include "scmi_harness.h"

static void test_odr_zero (hegel_testcase *tc)
{
  mock_reset (tc);
  struct scmi_sensor_info *info = harness_info (tc, HEGEL_DRAW_BOOL ());
  struct iio_dev *d = harness_dev (info);
  mock_cfg = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  hegel_note (tc, "write sampling_frequency 0");
  int ret = scmi_iio_write_raw (d, &harness_chan0, 0, 0, IIO_CHAN_INFO_SAMP_FREQ);
  HEGEL_ASSERT (ret < 0, "0 Hz accepted, ret %d", ret);
  HEGEL_ASSERT (mock_set_calls == 0, "config_set called for 0 Hz");
}

int main (void)
{
  hegel_run_test_n (test_odr_zero, 50);
  return 0;
}
