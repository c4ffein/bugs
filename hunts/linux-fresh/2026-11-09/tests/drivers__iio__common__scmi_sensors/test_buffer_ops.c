/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Buffer setup ops and write_raw dispatch:
**   - preenable sends one config_set with the enable bit, plus the timestamp
**     enable bit exactly when the sensor is timestamped; returns its error;
**   - postdisable sends one config_set with the enable bit clear; returns its
**     error;
**   - write_raw with any mask but SAMP_FREQ is -EINVAL, platform untouched;
**   - read_raw / read_avail with an unknown mask are -EINVAL. */
#include "scmi_harness.h"

static void test_buffer_ops (hegel_testcase *tc)
{
  mock_reset (tc);
  bool ts = HEGEL_DRAW_BOOL ();
  struct scmi_sensor_info *info = harness_info (tc, ts);
  struct iio_dev *d = harness_dev (info);
  int op = hegel_draw_int (tc, 0, 4);
  int err = HEGEL_DRAW_BOOL () ? 0 : -hegel_draw_int (tc, 1, 133);
  mock_set_err = err;
  mock_cfg = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  long mask = hegel_draw_int (tc, 0, 40);
  int val = 0, val2 = 0, type = 0, length = 0, ret;
  const int *vals = NULL;
  char msg[96];
  snprintf (msg, sizeof msg, "op %d timestamped %d err %d mask %ld", op, ts, err, mask);
  hegel_note (tc, msg);
  switch (op) {
  case 0:
    ret = scmi_iio_buffer_ops.preenable (d);
    HEGEL_ASSERT (ret == err && mock_set_calls == 1, "preenable ret %d calls %d", ret,
                  mock_set_calls);
    HEGEL_ASSERT ((mock_set_log[0] & 1) == 1, "preenable did not enable: 0x%x", mock_set_log[0]);
    HEGEL_ASSERT (!!(mock_set_log[0] & 2) == ts, "timestamp bit 0x%x, timestamped %d",
                  mock_set_log[0], ts);
    break;
  case 1:
    ret = scmi_iio_buffer_ops.postdisable (d);
    HEGEL_ASSERT (ret == err && mock_set_calls == 1, "postdisable ret %d calls %d", ret,
                  mock_set_calls);
    HEGEL_ASSERT ((mock_set_log[0] & 1) == 0, "postdisable left enabled: 0x%x", mock_set_log[0]);
    break;
  case 2:
    hegel_assume (tc, mask != IIO_CHAN_INFO_SAMP_FREQ);
    ret = scmi_iio_write_raw (d, &harness_chan0, 1, 0, mask);
    HEGEL_ASSERT (ret == -EINVAL && mock_set_calls == 0, "write_raw mask %ld: %d", mask, ret);
    break;
  case 3:
    hegel_assume (tc, mask != IIO_CHAN_INFO_SAMP_FREQ && mask != IIO_CHAN_INFO_SCALE &&
                  mask != IIO_CHAN_INFO_RAW);
    ret = scmi_iio_read_raw (d, &harness_chan0, &val, &val2, mask);
    HEGEL_ASSERT (ret == -EINVAL && mock_set_calls == 0, "read_raw mask %ld: %d", mask, ret);
    break;
  case 4:
    hegel_assume (tc, mask != IIO_CHAN_INFO_SAMP_FREQ);
    ret = scmi_iio_read_avail (d, &harness_chan0, &vals, &type, &length, mask);
    HEGEL_ASSERT (ret == -EINVAL, "read_avail mask %ld: %d", mask, ret);
    break;
  }
}

int main (void)
{
  hegel_run_test_n (test_buffer_ops, 500);
  return 0;
}
