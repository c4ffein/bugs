/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* in_accel_{x,y,z}_raw (scmi_iio_read_raw, IIO_CHAN_INFO_RAW ->
** scmi_iio_read_channel_data), against a model of the platform:
**   - buffer enabled: -EBUSY, the platform untouched;
**   - otherwise: config_set(enable) then reading_get_timestamped then
**     config_set(disable); the first failing step's error is returned and no
**     later step runs;
**   - success: IIO_VAL_INT_64 with val/val2 the low/high 32 bits of the
**     channel's own axis reading. */
#include "scmi_harness.h"

static void test_read_channel_raw (hegel_testcase *tc)
{
  mock_reset (tc);
  struct scmi_sensor_info *info = harness_info (tc, HEGEL_DRAW_BOOL ());
  struct iio_dev *d = harness_dev (info);
  int axis = hegel_draw_int (tc, 0, SCMI_IIO_NUM_OF_AXIS - 1);
  for (int i = 0; i < SCMI_IIO_NUM_OF_AXIS; i++)
    mock_readings[i].value = hegel_draw_i64 (tc, INT64_MIN, INT64_MAX);
  d->shim_buffer_enabled = hegel_draw_int (tc, 0, 7) == 0;
  int fail_step = hegel_draw_int (tc, 0, 6);    /* 1 enable, 2 read, 3 disable */
  if (fail_step == 1) { mock_set_err = -EIO; mock_set_fail_at = 1; }
  if (fail_step == 2) mock_read_err = -ETIMEDOUT;
  if (fail_step == 3) { mock_set_err = -EPROTO; mock_set_fail_at = 2; }
  if (fail_step > 3) fail_step = 0;

  struct iio_chan_spec ch = harness_chan0;
  ch.scan_index = axis;
  int val = 0, val2 = 0;
  int ret = scmi_iio_read_raw (d, &ch, &val, &val2, IIO_CHAN_INFO_RAW);
  char msg[96];
  snprintf (msg, sizeof msg, "axis %d busy %d fail_step %d -> ret %d, %d config_set calls",
            axis, d->shim_buffer_enabled, fail_step, ret, mock_set_calls);
  hegel_note (tc, msg);

  if (d->shim_buffer_enabled) {
    HEGEL_ASSERT (ret == -EBUSY && mock_set_calls == 0, "busy: ret %d calls %d", ret,
                  mock_set_calls);
    return;
  }
  switch (fail_step) {
  case 1:
    HEGEL_ASSERT (ret == -EIO && mock_set_calls == 1, "enable failure: ret %d", ret);
    return;
  case 2:
    HEGEL_ASSERT (ret == -ETIMEDOUT && mock_set_calls == 1, "read failure: ret %d", ret);
    return;
  case 3:
    HEGEL_ASSERT (ret == -EPROTO && mock_set_calls == 2, "disable failure: ret %d", ret);
    return;
  }
  HEGEL_ASSERT (ret == IIO_VAL_INT_64, "ret %d", ret);
  HEGEL_ASSERT (mock_set_calls == 2, "%d config_set calls", mock_set_calls);
  HEGEL_ASSERT ((mock_set_log[0] & 1) == 1 && (mock_set_log[1] & 1) == 0,
                "enable/disable sequence 0x%x 0x%x", mock_set_log[0], mock_set_log[1]);
  u64 v = (u64) mock_readings[axis].value;
  HEGEL_ASSERT ((u32) val == (u32) v && (u32) val2 == (u32) (v >> 32),
                "axis %d: val 0x%08x val2 0x%08x, reading 0x%016llx", axis, (u32) val,
                (u32) val2, (unsigned long long) v);
}

int main (void)
{
  hegel_run_test_n (test_read_channel_raw, 1000);
  return 0;
}
