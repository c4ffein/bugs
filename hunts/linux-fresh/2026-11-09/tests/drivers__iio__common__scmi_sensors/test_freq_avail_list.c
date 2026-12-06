/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* scmi_iio_set_sampling_freq_avail + scmi_iio_read_avail, discrete list:
** for 1..16 platform update intervals (secs * 10^exp, exp in [-9, 0], each
** below 2^32 ns, reserved bits 21..31 random), sampling_frequency_available is
** IIO_AVAIL_LIST of IIO_VAL_INT_PLUS_MICRO pairs, length 2*count, entry i
** being the 64-bit model frequency of interval i.  Green control. */
#include "scmi_harness.h"

static void test_freq_avail_list (hegel_testcase *tc)
{
  mock_reset (tc);
  struct scmi_sensor_info *info = harness_info (tc, false);
  int count = hegel_draw_int (tc, 1, 16);
  u32 *desc = info->intervals.prealloc_pool;
  if (count >= SCMI_MAX_PREALLOC_POOL) desc = hegel_alloc (tc, count * sizeof (u32));
  u64 hz[16], uhz[16];
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (int i = 0; i < count; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int exp = hegel_draw_int (tc, -9, 0);
    u64 cap = 4294967295ULL / pow10_u64[exp + 9];
    if (cap > 65535) cap = 65535;
    u32 secs = (u32) hegel_draw_u64 (tc, 1, cap);
    u32 high = (u32) hegel_draw_int (tc, 0, 0x7FF);
    desc[i] = intvl_make (secs, exp, high);
    u64 ns;
    model_interval_ns (secs, exp, &ns);
    model_freq (ns, &hz[i], &uhz[i]);
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);
  info->intervals.segmented = false;
  info->intervals.count = count;
  info->intervals.desc = desc;
  struct iio_dev *d = harness_dev (info);

  int ret = scmi_iio_set_sampling_freq_avail (d);
  HEGEL_ASSERT (ret == 0, "set_sampling_freq_avail: %d", ret);
  const int *vals = NULL;
  int type = -1, length = -1;
  ret = scmi_iio_read_avail (d, &harness_chan0, &vals, &type, &length, IIO_CHAN_INFO_SAMP_FREQ);
  HEGEL_ASSERT (ret == IIO_AVAIL_LIST, "read_avail returned %d", ret);
  HEGEL_ASSERT (type == IIO_VAL_INT_PLUS_MICRO, "type %d", type);
  HEGEL_ASSERT (length == 2 * count, "length %d for %d intervals", length, count);
  for (int i = 0; i < count; i++) {
    HEGEL_ASSERT ((u64) vals[2 * i] == hz[i] && (u64) vals[2 * i + 1] == uhz[i],
                  "entry %d (desc 0x%08x): %d.%06d, model %llu.%06llu", i, desc[i],
                  vals[2 * i], vals[2 * i + 1], (unsigned long long) hz[i],
                  (unsigned long long) uhz[i]);
  }
}

int main (void)
{
  hegel_run_test_n (test_freq_avail_list, 1000);
  return 0;
}
