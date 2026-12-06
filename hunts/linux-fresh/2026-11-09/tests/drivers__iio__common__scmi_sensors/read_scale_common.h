/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared body of test_read_scale*: in_accel_scale (scmi_iio_read_raw with
** IIO_CHAN_INFO_SCALE) must report exactly 10^scale for the channel's axis:
** IIO_VAL_INT val = 10^scale for scale >= 0, IIO_VAL_FRACTIONAL val/val2 =
** 1/10^-scale for scale < 0. */
#ifndef READ_SCALE_COMMON_H
#define READ_SCALE_COMMON_H
#include "scmi_harness.h"

static void check_scale (hegel_testcase *tc, int scale)
{
  struct scmi_sensor_info *info = harness_info (tc, false);
  int axis = hegel_draw_int (tc, 0, SCMI_IIO_NUM_OF_AXIS - 1);
  for (int i = 0; i < SCMI_IIO_NUM_OF_AXIS; i++)
    info->axis[i].scale = (i == axis) ? scale : hegel_draw_int (tc, -16, 15);
  struct iio_dev *d = harness_dev (info);
  struct iio_chan_spec ch = harness_chan0;
  ch.scan_index = axis;
  ch.channel2 = IIO_MOD_X + axis;
  char msg[64];
  snprintf (msg, sizeof msg, "axis %d scale %d", axis, scale);
  hegel_note (tc, msg);
  int val = 0, val2 = 0;
  int ret = scmi_iio_read_raw (d, &ch, &val, &val2, IIO_CHAN_INFO_SCALE);
  if (scale >= 0) {
    HEGEL_ASSERT (ret == IIO_VAL_INT, "ret %d for scale %d", ret, scale);
    HEGEL_ASSERT ((u64) (unsigned) val == pow10_u64[scale] && val > 0,
                  "scale %d reported as %d", scale, val);
  } else {
    HEGEL_ASSERT (ret == IIO_VAL_FRACTIONAL, "ret %d for scale %d", ret, scale);
    HEGEL_ASSERT (val == 1 && val2 > 0 && (u64) val2 == pow10_u64[-scale],
                  "scale %d reported as %d/%d", scale, val, val2);
  }
}

#endif
