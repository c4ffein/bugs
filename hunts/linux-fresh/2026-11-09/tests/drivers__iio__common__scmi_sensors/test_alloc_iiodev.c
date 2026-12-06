/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* scmi_alloc_iiodev against a model of its channel setup.  Axes get a type
** (accel, gyro, or any other unit code) and a name; the modifier is the
** character after the LAST '_' of the name (X/Y/Z), the IIO type follows the
** SCMI unit (m/s^2 -> IIO_ACCEL, rad/s -> IIO_ANGL_VEL).  Properties:
**   - ERR_PTR(-EINVAL) iff some axis has another unit or a name without a
**     valid modifier; ERR_PTR(err) when the notifier registration fails;
**   - otherwise: num_axis + 1 channels, channel i typed/modified from axis i
**     with scan_index = axis id, 64-bit signed LE scan type, SCALE+RAW
**     separate and SAMP_FREQ shared by type, the raw_available ext attribute,
**     and a soft timestamp channel last; the update notifier registered is
**     the device's own. */
#include "scmi_harness.h"

static int model_type (unsigned t, enum iio_chan_type *out)
{
  if (t == METERS_SEC_SQUARED) { *out = IIO_ACCEL; return 0; }
  if (t == RADIANS_SEC) { *out = IIO_ANGL_VEL; return 0; }
  return -EINVAL;
}

static int model_mod (const char *name, int *out)
{
  const char *u = strrchr (name, '_');
  if (!u) return -EINVAL;
  switch (u[1]) {
  case 'X': *out = IIO_MOD_X; return 0;
  case 'Y': *out = IIO_MOD_Y; return 0;
  case 'Z': *out = IIO_MOD_Z; return 0;
  default: return -EINVAL;
  }
}

static void test_alloc_iiodev (hegel_testcase *tc)
{
  mock_reset (tc);
  struct scmi_sensor_info *info = harness_info (tc, HEGEL_DRAW_BOOL ());
  enum iio_chan_type want_type[SCMI_IIO_NUM_OF_AXIS];
  int want_mod[SCMI_IIO_NUM_OF_AXIS];
  bool valid = true;
  char msg[128];
  for (int i = 0; i < SCMI_IIO_NUM_OF_AXIS; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int pick = hegel_draw_int (tc, 0, 4);
    unsigned t = pick <= 1 ? METERS_SEC_SQUARED : pick <= 3 ? RADIANS_SEC
                                                             : (unsigned) hegel_draw_int (tc, 0, 255);
    info->axis[i].type = t;
    if (hegel_draw_int (tc, 0, 3) != 0) {
      static const char *good[3] = { "gyro_X", "gyro_Y", "gyro_Z" };
      strcpy (info->axis[i].name, good[hegel_draw_int (tc, 0, 2)]);
    } else {
      hegel_draw_regex (tc, "[a-z]{0,4}(_[XYZxa]?[a-zXYZ_]{0,2}){0,2}", info->axis[i].name,
                        SCMI_SHORT_NAME_MAX_SIZE);
    }
    if (model_type (t, &want_type[i]) || model_mod (info->axis[i].name, &want_mod[i]))
      valid = false;
    snprintf (msg, sizeof msg, "axis %d: type 0x%x name '%s'", i, t, info->axis[i].name);
    hegel_note (tc, msg);
    hegel_stop_span (tc, 0);
  }
  int nerr = hegel_draw_int (tc, 0, 9) == 0 ? -ENOMEM : 0;
  mock_notifier_err = nerr;

  struct scmi_handle handle;
  memset (&handle, 0, sizeof handle);
  handle.notify_ops = &mock_notify_ops;
  struct scmi_device *sdev = hegel_alloc (tc, sizeof (*sdev));
  sdev->handle = &handle;

  struct iio_dev *d = scmi_alloc_iiodev (sdev, &mock_ops, NULL, info);
  if (!valid) {
    HEGEL_ASSERT (IS_ERR (d) && PTR_ERR (d) == -EINVAL, "invalid axes accepted (%p)", (void *) d);
    return;
  }
  if (nerr) {
    HEGEL_ASSERT (IS_ERR (d) && PTR_ERR (d) == nerr, "notifier error lost (%p)", (void *) d);
    return;
  }
  HEGEL_ASSERT (!IS_ERR (d) && d, "valid sensor rejected: %ld", PTR_ERR (d));
  struct scmi_iio_priv *s = iio_priv (d);
  HEGEL_ASSERT (d->num_channels == SCMI_IIO_NUM_OF_AXIS + 1, "%d channels", d->num_channels);
  HEGEL_ASSERT (d->info == &scmi_iio_info && d->name == info->name, "info/name not set");
  HEGEL_ASSERT (mock_nb == &s->sensor_update_nb, "registered another notifier block");
  HEGEL_ASSERT (s->sensor_update_nb.notifier_call == scmi_iio_sensor_update_cb, "callback");
  HEGEL_ASSERT (s->freq_avail != NULL, "freq_avail not built");
  for (int i = 0; i < SCMI_IIO_NUM_OF_AXIS; i++) {
    const struct iio_chan_spec *c = &d->channels[i];
    HEGEL_ASSERT (c->type == want_type[i] && c->modified && c->channel2 == want_mod[i],
                  "channel %d: type %d mod %d, want %d %d", i, c->type, c->channel2,
                  want_type[i], want_mod[i]);
    HEGEL_ASSERT (c->scan_index == (int) info->axis[i].id, "channel %d scan_index %d", i,
                  c->scan_index);
    HEGEL_ASSERT (c->scan_type.sign == 's' && c->scan_type.realbits == 64 &&
                  c->scan_type.storagebits == 64 && c->scan_type.endianness == IIO_LE,
                  "channel %d scan type", i);
    HEGEL_ASSERT (c->info_mask_separate == (long) (BIT (IIO_CHAN_INFO_SCALE) | BIT (IIO_CHAN_INFO_RAW)) &&
                  c->info_mask_shared_by_type == (long) BIT (IIO_CHAN_INFO_SAMP_FREQ) &&
                  c->info_mask_shared_by_type_available == (long) BIT (IIO_CHAN_INFO_SAMP_FREQ),
                  "channel %d info masks", i);
    HEGEL_ASSERT (c->ext_info && c->ext_info[0].name &&
                  strcmp (c->ext_info[0].name, "raw_available") == 0 && !c->ext_info[1].name,
                  "channel %d ext_info", i);
  }
  const struct iio_chan_spec *t = &d->channels[SCMI_IIO_NUM_OF_AXIS];
  HEGEL_ASSERT (t->type == IIO_TIMESTAMP && t->scan_index == SCMI_IIO_NUM_OF_AXIS &&
                t->scan_type.storagebits == 64, "timestamp channel type %d scan_index %d",
                t->type, t->scan_index);
}

int main (void)
{
  hegel_run_test_n (test_alloc_iiodev, 1000);
  return 0;
}
