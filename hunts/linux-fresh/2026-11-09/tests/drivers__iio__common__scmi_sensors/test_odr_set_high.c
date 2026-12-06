/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* scmi_iio_write_raw(SAMP_FREQ) -> scmi_iio_set_odr_val: for a frequency in
** (4294.967295 Hz, INT_MAX Hz] the driver programs an update interval
** secs * 10^exp seconds within 0.1% of 1/f, keeps the other sensor_config
** bits, and asks for automatic rounding.  Above 2^32 uHz the u64 uHz is the
** divisor of a do_div(), whose divisor is a u32: expected red (or SIGFPE when
** uHz is a multiple of 2^32). */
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

static void test_odr_set_high (hegel_testcase *tc)
{
  check_set (tc, 4294967296ULL, (u64) INT_MAX * 1000000ULL + 999999ULL);
}

int main (void)
{
  hegel_run_test_n (test_odr_set_high, 1000);
  return 0;
}
