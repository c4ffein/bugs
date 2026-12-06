/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* scmi_iio_write_raw(SAMP_FREQ) -> scmi_iio_set_odr_val, below 16 uHz
** (uHz 1..15, i.e. periods of 66667 s .. 1e6 s, representable as
** secs * 10^exp with a positive exp): the driver must program an interval
** within 0.1% of 1/f.  It only ever uses exp <= 0, so sec = 1e6/uHz > 0xFFFF
** is silently masked by FIELD_PREP: expected red. */
#include "scmi_harness.h"

static void check_set (hegel_testcase *tc, u64 uhz_lo, u64 uhz_hi)
{
  mock_reset (tc);
  bool ts = HEGEL_DRAW_BOOL ();
  struct scmi_sensor_info *info = harness_info (tc, ts);
  struct iio_dev *d = harness_dev (info);
  u64 uhz = hegel_draw_u64 (tc, uhz_lo, uhz_hi);
  u32 before = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  int val = (int) (uhz / 1000000), val2 = (int) (uhz % 1000000);
  mock_cfg = before;

  char msg[160];
  snprintf (msg, sizeof msg, "write sampling_frequency %d.%06d (uHz=%llu) cfg0=0x%08x",
            val, val2, (unsigned long long) uhz, before);
  hegel_note (tc, msg);

  int ret = scmi_iio_write_raw (d, &harness_chan0, val, val2, IIO_CHAN_INFO_SAMP_FREQ);
  HEGEL_ASSERT (ret == 0, "valid frequency %d.%06d rejected: %d", val, val2, ret);
  HEGEL_ASSERT (mock_set_calls == 1, "config_set called %d times", mock_set_calls);

  u32 cfg = mock_cfg;
  double interval = (double) cfg_secs (cfg) * pow (10.0, cfg_exp (cfg));
  double want = 1e6 / (double) uhz;
  snprintf (msg, sizeof msg, "cfg=0x%08x secs=%u exp=%d -> %.9g s, want %.9g s",
            cfg, cfg_secs (cfg), cfg_exp (cfg), interval, want);
  hegel_note (tc, msg);
  HEGEL_ASSERT (fabs (interval - want) <= want * 1e-3,
                "programmed interval %.9g s, want %.9g s", interval, want);
  HEGEL_ASSERT (((cfg >> 9) & 3) == SCMI_SENS_CFG_ROUND_AUTO, "round bits 0x%x", (cfg >> 9) & 3);
  HEGEL_ASSERT ((cfg & 1) == (before & 1), "enable bit changed");
  if (ts)
    HEGEL_ASSERT (cfg & 2, "timestamp enable bit not set on a timestamped sensor");
  else
    HEGEL_ASSERT ((cfg & 2) == (before & 2), "timestamp bit changed");
  HEGEL_ASSERT ((cfg & 0x1FC) == (before & 0x1FC), "reserved bits 2..8 changed");
}

static void test_odr_set_low (hegel_testcase *tc)
{
  check_set (tc, 1, 15);
}

int main (void)
{
  hegel_run_test_n (test_odr_set_low, 1000);
  return 0;
}
