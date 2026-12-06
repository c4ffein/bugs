/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared harness for drivers/iio/common/scmi_sensors/scmi_iio.c.
**
** The driver is #included straight from the kernel checkout (so its static
** functions are reachable), over the shims in shim/.  A mock SCMI sensor
** protocol stands in for the firmware: config_get / config_set keep one u32
** sensor_config the way an ideal platform would (it stores what it is told),
** reading_get_timestamped returns mock_readings[]. */
#ifndef SCMI_HARNESS_H
#define SCMI_HARNESS_H

#include <math.h>
#include <inttypes.h>
#include "kshim.h"

#include <lib/math/int_pow.c>
#include <drivers/iio/common/scmi_sensors/scmi_iio.c>

/* ---- the mock platform ---- */
static u32 mock_cfg;
static int mock_get_err;
static int mock_set_err;          /* returned by every config_set when non-zero */
static int mock_set_fail_at;      /* 1-based call number that fails, 0 = none */
static int mock_read_err;
static int mock_set_calls;
static u32 mock_set_log[8];
static struct scmi_sensor_reading mock_readings[SCMI_IIO_NUM_OF_AXIS];
static int mock_notifier_err;
static struct notifier_block *mock_nb;

static int mock_config_get (const struct scmi_protocol_handle *ph, u32 id, u32 *cfg)
{
  (void) ph; (void) id;
  if (mock_get_err) return mock_get_err;
  *cfg = mock_cfg;
  return 0;
}

static int mock_config_set (const struct scmi_protocol_handle *ph, u32 id, u32 cfg)
{
  (void) ph; (void) id;
  if (mock_set_calls < 8) mock_set_log[mock_set_calls] = cfg;
  mock_set_calls++;
  if (mock_set_err && (mock_set_fail_at == 0 || mock_set_fail_at == mock_set_calls))
    return mock_set_err;
  mock_cfg = cfg;
  return 0;
}

static int mock_reading_get_ts (const struct scmi_protocol_handle *ph, u32 id, u8 count,
                                struct scmi_sensor_reading *r)
{
  (void) ph; (void) id;
  if (mock_read_err) return mock_read_err;
  for (int i = 0; i < count && i < SCMI_IIO_NUM_OF_AXIS; i++) r[i] = mock_readings[i];
  return 0;
}

static const struct scmi_sensor_proto_ops mock_ops = {
  .config_get = mock_config_get,
  .config_set = mock_config_set,
  .reading_get_timestamped = mock_reading_get_ts,
};

static int mock_notifier_register (struct scmi_device *sdev, u8 proto_id, u8 evt_id,
                                   const u32 *src_id, struct notifier_block *nb)
{
  (void) sdev; (void) proto_id; (void) evt_id; (void) src_id;
  if (mock_notifier_err) return mock_notifier_err;
  mock_nb = nb;
  return 0;
}

static const struct scmi_notify_ops mock_notify_ops = {
  .devm_event_notifier_register = mock_notifier_register,
};

static void mock_reset (hegel_testcase *tc)
{
  kshim_tc = tc;
  mock_cfg = 0;
  mock_get_err = mock_set_err = mock_set_fail_at = mock_read_err = 0;
  mock_set_calls = 0;
  memset (mock_set_log, 0, sizeof (mock_set_log));
  memset (mock_readings, 0, sizeof (mock_readings));
  mock_notifier_err = 0;
  mock_nb = NULL;
  memset (kshim_pushed_data, 0, sizeof (kshim_pushed_data));
  kshim_pushed_ts = 0;
  kshim_push_count = 0;
}

/* ---- sensor descriptions ---- */

/* A valid 3-axis accelerometer as the SCMI sensor protocol would build it
** (scales and exponents are 5-bit signed fields in the protocol: -16..15). */
static struct scmi_sensor_info *harness_info (hegel_testcase *tc, bool timestamped)
{
  static const char *names[3] = { "accel_X", "accel_Y", "accel_Z" };
  struct scmi_sensor_info *info = hegel_alloc (tc, sizeof (*info));
  info->id = 7;
  info->type = METERS_SEC_SQUARED;
  info->timestamped = timestamped;
  info->num_axis = SCMI_IIO_NUM_OF_AXIS;
  info->axis = hegel_alloc (tc, SCMI_IIO_NUM_OF_AXIS * sizeof (*info->axis));
  for (int i = 0; i < SCMI_IIO_NUM_OF_AXIS; i++) {
    info->axis[i].id = i;
    info->axis[i].type = METERS_SEC_SQUARED;
    strcpy (info->axis[i].name, names[i]);
  }
  strcpy (info->name, "scmi-accel");
  info->intervals.segmented = false;
  info->intervals.count = 1;
  info->intervals.desc = info->intervals.prealloc_pool;
  info->intervals.desc[0] = (1000u << 5) | (0x1Fu & (u32) -6);   /* 1000 us */
  return info;
}

/* An iio_dev wired to the mock, as scmi_alloc_iiodev() would wire it, without
** the channel setup (tests that need it call scmi_alloc_iiodev itself). */
static struct iio_dev *harness_dev (const struct scmi_sensor_info *info)
{
  struct iio_dev *d = devm_iio_device_alloc (NULL, sizeof (struct scmi_iio_priv));
  struct scmi_iio_priv *s = iio_priv (d);
  d->modes = INDIO_DIRECT_MODE;
  d->info = &scmi_iio_info;
  s->sensor_ops = &mock_ops;
  s->ph = NULL;
  s->sensor_info = info;
  s->indio_dev = d;
  s->sensor_update_nb.notifier_call = scmi_iio_sensor_update_cb;
  mutex_init (&s->lock);
  return d;
}

/* ---- decoding helpers (written from the SCMI spec / the header masks) ---- */
static inline int sext5 (u32 v) { v &= 0x1F; return (v & 0x10) ? (int) v - 32 : (int) v; }
static inline u32 cfg_secs (u32 cfg) { return (cfg >> 16) & 0xFFFF; }
static inline int cfg_exp (u32 cfg) { return sext5 (cfg >> 11); }
static inline u32 cfg_make (u32 secs, int exp, u32 low11)
{
  return ((secs & 0xFFFF) << 16) | (((u32) exp & 0x1F) << 11) | (low11 & 0x7FF);
}
static inline u32 intvl_make (u32 secs, int exp, u32 high11)
{
  return ((high11 & 0x7FF) << 21) | ((secs & 0xFFFF) << 5) | ((u32) exp & 0x1F);
}

static const u64 pow10_u64[20] = {
  1ULL, 10ULL, 100ULL, 1000ULL, 10000ULL, 100000ULL, 1000000ULL, 10000000ULL,
  100000000ULL, 1000000000ULL, 10000000000ULL, 100000000000ULL, 1000000000000ULL,
  10000000000000ULL, 100000000000000ULL, 1000000000000000ULL, 10000000000000000ULL,
  100000000000000000ULL, 1000000000000000000ULL, 10000000000000000000ULL,
};

/* Model: interval in ns of (secs, exp) = secs * 10^(exp+9) s, truncated, with
** full 64-bit arithmetic.  Returns false when it does not fit in a u64. */
static bool model_interval_ns (u32 secs, int exp, u64 *out)
{
  int k = exp + 9;
  if (k >= 0) {
    if (k > 19) return secs == 0 ? (*out = 0, true) : false;
    if (secs != 0 && pow10_u64[k] > UINT64_MAX / secs) return false;
    *out = (u64) secs * pow10_u64[k];
    return true;
  }
  if (-k > 19) { *out = 0; return true; }
  *out = (u64) secs / pow10_u64[-k];
  return true;
}

/* Model: the frequency of an interval of ns nanoseconds as Hz + uHz, both
** truncated, as convert_ns_to_freq() means to compute it. */
static void model_freq (u64 ns, u64 *hz, u64 *uhz)
{
  *hz = 1000000000ULL / ns;
  *uhz = ((1000000000ULL % ns) * 1000000ULL) / ns;
}

static const struct iio_chan_spec harness_chan0 = {
  .type = IIO_ACCEL, .modified = 1, .channel2 = IIO_MOD_X, .scan_index = 0,
};

#endif /* SCMI_HARNESS_H */
