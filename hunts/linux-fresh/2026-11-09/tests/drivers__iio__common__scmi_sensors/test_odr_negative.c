/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* A negative sampling frequency ("-5", "-0.25": the IIO core hands the driver
** val < 0, or val == 0 with val2 < 0) has no meaning.  Property: the driver
** rejects it and sends nothing to the platform.  scmi_iio_set_odr_val computes
** uHz = val * 1000000UL + val2 in u64, so a negative value wraps to a huge
** frequency and some of them program a garbage interval (or divide by a u32
** that truncated to 0).  Expected red?: this is input validation the driver
** never does, not a documented contract. */
#include "scmi_harness.h"

static void test_odr_negative (hegel_testcase *tc)
{
  mock_reset (tc);
  struct scmi_sensor_info *info = harness_info (tc, HEGEL_DRAW_BOOL ());
  struct iio_dev *d = harness_dev (info);
  int val, val2;
  if (HEGEL_DRAW_BOOL ()) {
    val = 0;
    val2 = hegel_draw_int (tc, -999999, -1);
  } else {
    val = hegel_draw_int (tc, INT_MIN, -1);
    val2 = hegel_draw_int (tc, -999999, 999999);
  }
  mock_cfg = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  char msg[96];
  snprintf (msg, sizeof msg, "write sampling_frequency val=%d val2=%d", val, val2);
  hegel_note (tc, msg);
  int ret = scmi_iio_write_raw (d, &harness_chan0, val, val2, IIO_CHAN_INFO_SAMP_FREQ);
  snprintf (msg, sizeof msg, "ret=%d cfg=0x%08x set_calls=%d", ret, mock_cfg, mock_set_calls);
  hegel_note (tc, msg);
  HEGEL_ASSERT (ret < 0, "negative frequency accepted (val=%d val2=%d)", val, val2);
  HEGEL_ASSERT (mock_set_calls == 0, "config_set called for a negative frequency");
}

int main (void)
{
  hegel_run_test_n (test_odr_negative, 1000);
  return 0;
}
