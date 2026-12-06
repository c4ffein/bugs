/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared body of the test_odr_get_* tests: program the mock platform with a
** sensor_config holding (secs, exp), read in_accel_sampling_frequency through
** scmi_iio_read_raw(SAMP_FREQ), compare with the 64-bit model. */
#ifndef ODR_GET_COMMON_H
#define ODR_GET_COMMON_H
#include "scmi_harness.h"

static void check_get (hegel_testcase *tc, u32 secs, int exp)
{
  struct scmi_sensor_info *info = harness_info (tc, false);
  struct iio_dev *d = harness_dev (info);
  u32 low11 = (u32) hegel_draw_int (tc, 0, 0x7FF);
  bool fail = hegel_draw_int (tc, 0, 15) == 0;
  mock_cfg = cfg_make (secs, exp, low11);
  if (fail) mock_get_err = -EIO;

  u64 ns = 0;
  bool fits = model_interval_ns (secs, exp, &ns);
  hegel_assume (tc, fits && ns >= 1);
  u64 hz, uhz;
  model_freq (ns, &hz, &uhz);

  char msg[160];
  snprintf (msg, sizeof msg, "cfg=0x%08x secs=%u exp=%d -> interval %llu ns, model %llu.%06llu Hz",
            mock_cfg, secs, exp, (unsigned long long) ns, (unsigned long long) hz,
            (unsigned long long) uhz);
  hegel_note (tc, msg);

  int val = -1, val2 = -1;
  int ret = scmi_iio_read_raw (d, &harness_chan0, &val, &val2, IIO_CHAN_INFO_SAMP_FREQ);
  if (fail) {
    HEGEL_ASSERT (ret == -EIO, "config_get error not propagated: %d", ret);
    return;
  }
  HEGEL_ASSERT (ret == IIO_VAL_INT_PLUS_MICRO, "read_raw returned %d", ret);
  HEGEL_ASSERT ((u64) val == hz && (u64) val2 == uhz,
                "sampling_frequency %d.%06d, model %llu.%06llu (interval %llu ns)",
                val, val2, (unsigned long long) hz, (unsigned long long) uhz,
                (unsigned long long) ns);
}

#endif
