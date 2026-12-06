/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* scmi_iio_sensor_update_cb, the SENSOR_UPDATE notification handler: it
** pushes the three axis values and a nanosecond timestamp to the IIO buffer.
** Properties (model):
**   - readings_count == 0: NOTIFY_DONE, nothing pushed;
**   - otherwise NOTIFY_OK, one push, data[i] == readings[i].value;
**   - untimestamped sensor: the timestamp is ktime_to_ns(report->timestamp);
**   - timestamped sensor: readings[0].timestamp is in units of
**     10^tstamp_scale s (tstamp_scale a 5-bit signed field, -16..15), and the
**     pushed value is exactly time * 10^(tstamp_scale + 9) ns, truncated,
**     whenever that fits in an s64 (time is drawn so it does). */
#include "scmi_harness.h"

static void test_update_cb (hegel_testcase *tc)
{
  mock_reset (tc);
  bool ts = HEGEL_DRAW_BOOL ();
  struct scmi_sensor_info *info = harness_info (tc, ts);
  int scale = ts ? hegel_draw_int (tc, -16, 15) : 0;
  info->tstamp_scale = scale;
  struct iio_dev *d = harness_dev (info);
  struct scmi_iio_priv *s = iio_priv (d);

  struct scmi_sensor_update_report *r =
    hegel_alloc (tc, sizeof (*r) + SCMI_IIO_NUM_OF_AXIS * sizeof (r->readings[0]));
  r->sensor_id = info->id;
  r->readings_count = hegel_draw_int (tc, 0, 9) == 0 ? 0 : SCMI_IIO_NUM_OF_AXIS;
  r->timestamp = hegel_draw_i64 (tc, INT64_MIN, INT64_MAX);
  for (int i = 0; i < SCMI_IIO_NUM_OF_AXIS; i++) {
    r->readings[i].value = hegel_draw_i64 (tc, INT64_MIN, INT64_MAX);
    r->readings[i].timestamp = hegel_draw_u64 (tc, 0, UINT64_MAX);
  }
  int64_t want_ts = r->timestamp;
  if (ts) {
    int k = scale + 9;
    u64 t;
    if (k < 0) {
      t = r->readings[0].timestamp;
      want_ts = (int64_t) (t / pow10_u64[-k]);
    } else {
      u64 bound = k <= 18 ? (u64) INT64_MAX / pow10_u64[k] : 0;
      t = hegel_draw_u64 (tc, 0, bound);
      r->readings[0].timestamp = t;
      want_ts = k <= 18 ? (int64_t) (t * pow10_u64[k]) : 0;
    }
  }
  char msg[160];
  snprintf (msg, sizeof msg, "timestamped=%d tstamp_scale=%d count=%u t0=%llu ktime=%lld",
            ts, scale, r->readings_count, (unsigned long long) r->readings[0].timestamp,
            (long long) r->timestamp);
  hegel_note (tc, msg);

  int ret = scmi_iio_sensor_update_cb (&s->sensor_update_nb, SCMI_EVENT_SENSOR_UPDATE, r);
  if (r->readings_count == 0) {
    HEGEL_ASSERT (ret == NOTIFY_DONE && kshim_push_count == 0,
                  "empty report: ret %d, %d pushes", ret, kshim_push_count);
    return;
  }
  HEGEL_ASSERT (ret == NOTIFY_OK, "ret %d", ret);
  HEGEL_ASSERT (kshim_push_count == 1, "%d pushes", kshim_push_count);
  for (int i = 0; i < SCMI_IIO_NUM_OF_AXIS; i++)
    HEGEL_ASSERT (kshim_pushed_data[i] == r->readings[i].value,
                  "axis %d pushed %lld, read %lld", i, (long long) kshim_pushed_data[i],
                  (long long) r->readings[i].value);
  HEGEL_ASSERT (kshim_pushed_ts == want_ts, "pushed timestamp %lld ns, want %lld ns",
                (long long) kshim_pushed_ts, (long long) want_ts);
}

int main (void)
{
  hegel_run_test_n (test_update_cb, 1000);
  return 0;
}
