/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model: iio_read_max_channel_raw() / iio_read_min_channel_raw() /
** iio_read_avail_channel_raw() on a scripted read_avail():
**   no RAW "_available" bit                       -> -EINVAL
**   read_avail error                              -> passed through
**   IIO_AVAIL_RANGE [min, step, max]: INT -> vals[0] / vals[2];
**     other types (pairs) -> integer parts vals[0] / vals[4]
**   IIO_AVAIL_LIST: length <= 0 -> -EINVAL; INT -> the min / max element;
**     other types -> -EINVAL
**   any other read_avail return                   -> -EINVAL
**   avail_channel_raw: the list, -EINVAL unless the type is INT */
#include <stdlib.h>
#include "inkern_gen.h"

static void test_minmax (hegel_testcase * tc)
{
  struct prov_dev * p = prov_new ();
  struct iio_channel chan = { .indio_dev = &p->op.indio_dev, .channel = &p->chans[0] };
  int has_bit = hegel_draw_int (tc, 0, 5) != 0;
  int kind = hegel_draw_int (tc, 0, 3);       /* 0 list, 1 range, 2 error, 3 bogus ret */
  int type = hegel_draw_bool (tc) ? IIO_VAL_INT : IIO_VAL_INT_PLUS_MICRO;
  int n, max = 0x5a5a, min = 0x5a5a, rmax, rmin, wmax, wmin, mx, mn, len;
  const int * vals;
  char note[96];

  if (has_bit) p->chans[0].info_mask_separate_available |= BIT (IIO_CHAN_INFO_RAW);
  p->avail_type = type;
  n = kind == 1 ? (type == IIO_VAL_INT ? 3 : 6) : hegel_draw_int (tc, -1, 16);
  for (int i = 0; i < 16; i++) p->avail_vals[i] = hegel_draw_int (tc, INT_MIN, INT_MAX);
  p->avail_len = n;
  p->avail_ret = kind == 0 ? IIO_AVAIL_LIST : kind == 1 ? IIO_AVAIL_RANGE
                 : kind == 2 ? -EIO : hegel_draw_int (tc, 2, 7);
  snprintf (note, sizeof note, "bit %d ret %d type %d len %d", has_bit, p->avail_ret, type, n);
  hegel_note (tc, note);

  if (!has_bit) wmax = wmin = -EINVAL;
  else if (kind == 2) wmax = wmin = -EIO;
  else if (kind == 3) wmax = wmin = -EINVAL;
  else if (kind == 1) {
    wmax = wmin = 0;
    mn = p->avail_vals[0];
    mx = type == IIO_VAL_INT ? p->avail_vals[2] : p->avail_vals[4];
  } else if (n <= 0 || type != IIO_VAL_INT) {
    wmax = wmin = -EINVAL;
  } else {
    wmax = wmin = 0;
    mn = mx = p->avail_vals[0];
    for (int i = 1; i < n; i++) {
      if (p->avail_vals[i] < mn) mn = p->avail_vals[i];
      if (p->avail_vals[i] > mx) mx = p->avail_vals[i];
    }
  }

  rmax = iio_read_max_channel_raw (&chan, &max);
  rmin = iio_read_min_channel_raw (&chan, &min);
  HEGEL_ASSERT (rmax == wmax && (rmax || max == mx), "max: ret %d val %d, model %d %d", rmax, max, wmax, mx);
  HEGEL_ASSERT (rmin == wmin && (rmin || min == mn), "min: ret %d val %d, model %d %d", rmin, min, wmin, mn);

  len = -7;
  rmax = iio_read_avail_channel_raw (&chan, &vals, &len);
  if (!has_bit) HEGEL_ASSERT (rmax == -EINVAL, "avail_raw without the bit: %d", rmax);
  else if (kind == 2) HEGEL_ASSERT (rmax == -EIO, "avail_raw error: %d", rmax);
  else if (type != IIO_VAL_INT) HEGEL_ASSERT (rmax == -EINVAL, "avail_raw non-INT: %d", rmax);
  else HEGEL_ASSERT (rmax == p->avail_ret && vals == p->avail_vals && len == n,
                     "avail_raw: ret %d len %d", rmax, len);
  free (p);
}

int main (void)
{
  hegel_run_test_n (test_minmax, 2000);
  return 0;
}
