/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Segmented intervals ({lowest interval, highest interval, step}, see
** struct scmi_sensor_intervals_info): read_avail reports IIO_AVAIL_RANGE,
** which the IIO core prints as "[min step max]" (industrialio-core.c
** iio_format_avail_range).  Property: the reported range is ordered,
** min <= max, and its endpoints are the frequencies of the highest and the
** lowest interval.  The driver stores f(lowest interval) -- the HIGHEST
** frequency -- first and f(highest interval) last, so the range is inverted
** whenever low < high: expected red?.  (Intervals kept in the green domain of
** test_freq_avail_list so only the ordering is checked.) */
#include "scmi_harness.h"

static u32 draw_interval (hegel_testcase *tc, u64 *ns)
{
  int exp = hegel_draw_int (tc, -9, 0);
  u64 cap = 4294967295ULL / pow10_u64[exp + 9];
  if (cap > 65535) cap = 65535;
  u32 secs = (u32) hegel_draw_u64 (tc, 1, cap);
  model_interval_ns (secs, exp, ns);
  return intvl_make (secs, exp, 0);
}

static void test_freq_avail_segmented (hegel_testcase *tc)
{
  mock_reset (tc);
  struct scmi_sensor_info *info = harness_info (tc, false);
  u32 *desc = info->intervals.prealloc_pool;
  u64 lo_ns, hi_ns, step_ns;
  desc[SCMI_SENS_INTVL_SEGMENT_LOW] = draw_interval (tc, &lo_ns);
  desc[SCMI_SENS_INTVL_SEGMENT_HIGH] = draw_interval (tc, &hi_ns);
  desc[SCMI_SENS_INTVL_SEGMENT_STEP] = draw_interval (tc, &step_ns);
  hegel_assume (tc, lo_ns < hi_ns);
  info->intervals.segmented = true;
  info->intervals.count = 3;
  struct iio_dev *d = harness_dev (info);

  HEGEL_ASSERT (scmi_iio_set_sampling_freq_avail (d) == 0, "set_sampling_freq_avail failed");
  const int *vals = NULL;
  int type = -1, length = -1;
  int ret = scmi_iio_read_avail (d, &harness_chan0, &vals, &type, &length, IIO_CHAN_INFO_SAMP_FREQ);
  HEGEL_ASSERT (ret == IIO_AVAIL_RANGE, "read_avail returned %d", ret);
  HEGEL_ASSERT (length == 6, "length %d", length);
  char msg[128];
  snprintf (msg, sizeof msg, "intervals low=%llu ns high=%llu ns step=%llu ns -> [%d.%06d %d.%06d %d.%06d]",
            (unsigned long long) lo_ns, (unsigned long long) hi_ns, (unsigned long long) step_ns,
            vals[0], vals[1], vals[2], vals[3], vals[4], vals[5]);
  hegel_note (tc, msg);
  u64 min_hz, min_uhz, max_hz, max_uhz;
  model_freq (hi_ns, &min_hz, &min_uhz);
  model_freq (lo_ns, &max_hz, &max_uhz);
  double rmin = vals[0] + vals[1] / 1e6, rmax = vals[4] + vals[5] / 1e6;
  HEGEL_ASSERT (rmin <= rmax, "range min %.6f > max %.6f", rmin, rmax);
  HEGEL_ASSERT ((u64) vals[0] == min_hz && (u64) vals[1] == min_uhz,
                "range min %d.%06d, want f(highest interval) %llu.%06llu",
                vals[0], vals[1], (unsigned long long) min_hz, (unsigned long long) min_uhz);
}

int main (void)
{
  hegel_run_test_n (test_freq_avail_segmented, 500);
  return 0;
}
