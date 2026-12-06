/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Robustness at probe time: scmi_iio_set_sampling_freq_avail runs on the
** update-interval descriptors the platform advertised (any u32 each: the
** SCMI sensor protocol copies them unchecked).  Property: it returns without
** trapping.  A descriptor whose interval is 0 ns (secs == 0, or a fine
** exponent) makes convert_ns_to_freq divide by zero while probing the
** device: expected red (SIGFPE).  Shrinks to the offending descriptor. */
#include "scmi_harness.h"

static void test_freq_avail_robust (hegel_testcase *tc)
{
  mock_reset (tc);
  struct scmi_sensor_info *info = harness_info (tc, false);
  bool seg = HEGEL_DRAW_BOOL ();
  int count = seg ? 3 : hegel_draw_int (tc, 1, 8);
  u32 *desc = info->intervals.prealloc_pool;
  char msg[64];
  for (int i = 0; i < count; i++) {
    desc[i] = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
    snprintf (msg, sizeof msg, "desc[%d] = 0x%08x", i, desc[i]);
    hegel_note (tc, msg);
  }
  info->intervals.segmented = seg;
  info->intervals.count = count;
  struct iio_dev *d = harness_dev (info);
  int ret = scmi_iio_set_sampling_freq_avail (d);
  hegel_note (tc, ret == 0 ? "returned 0" : "returned an error");
}

int main (void)
{
  hegel_run_test_n (test_freq_avail_robust, 500);
  return 0;
}
