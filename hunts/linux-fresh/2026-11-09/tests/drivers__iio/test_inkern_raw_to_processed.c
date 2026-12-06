/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model: the consumer conversions of inkern.c on a scripted provider:
**   iio_convert_raw_to_processed(chan, raw, &out, scale):
**     raw64 = raw (+ the offset when the channel has IIO_CHAN_INFO_OFFSET
**     and read_raw succeeds: INT / INT_PLUS_* use the integer part,
**     FRACTIONAL val/val2 toward zero, FRACTIONAL_LOG2 val >> val2; any
**     other type -EINVAL); with no usable SCALE: out = raw64 * scale; else
**     iio_multiply_value(out, raw64 * scale, scale type, ...)
**   iio_read_channel_processed_scale(chan, &out, scale): a PROCESSED
**     attribute is multiplied by scale, else RAW is read and converted
**   iio_read_channel_raw / _scale / _offset: the scripted values, -EINVAL
**     when the channel does not have that info bit
** Values are kept where every intermediate fits (|raw| <= 2^20, offsets
** <= 2^20, consumer scale <= 2^10) so only the logic is judged. */
#include <stdlib.h>
#include "inkern_gen.h"

static void draw_script (hegel_testcase * tc, struct script * s, int for_offset)
{
  static const int types[] = { IIO_VAL_INT, IIO_VAL_INT_PLUS_MICRO, IIO_VAL_INT_PLUS_NANO,
                               IIO_VAL_FRACTIONAL, IIO_VAL_FRACTIONAL_LOG2, -EIO,
                               IIO_VAL_INT_MULTIPLE };
  s->ret = types[hegel_draw_int (tc, 0, 6)];
  s->v0 = hegel_draw_int (tc, -(1 << 20), 1 << 20);
  switch (s->ret) {
  case IIO_VAL_INT_PLUS_MICRO: s->v1 = hegel_draw_int (tc, s->v0 ? 0 : -999999, 999999); break;
  case IIO_VAL_INT_PLUS_NANO: s->v1 = hegel_draw_int (tc, s->v0 ? 0 : -999999999, 999999999); break;
  case IIO_VAL_FRACTIONAL:
    s->v1 = hegel_draw_int (tc, 1, 1 << 16);
    if (hegel_draw_bool (tc)) s->v1 = -s->v1;
    break;
  case IIO_VAL_FRACTIONAL_LOG2: s->v1 = hegel_draw_int (tc, 0, for_offset ? 20 : 30); break;
  default: s->v1 = hegel_draw_int (tc, -3, 3); break;
  }
}

/* 0 + *out, or the error */
static int model_convert (const struct prov_dev * p, int has_off, int has_scale, int raw,
                          unsigned scale, long long * out)
{
  long long raw64 = raw;
  __int128 r;
  if (has_off && p->offset.ret >= 0) {
    int ov = p->offset.v0;
    switch (p->offset.ret) {
    case IIO_VAL_INT: case IIO_VAL_INT_PLUS_MICRO: case IIO_VAL_INT_PLUS_NANO: break;
    case IIO_VAL_FRACTIONAL: ov = p->offset.v0 / p->offset.v1; break;
    case IIO_VAL_FRACTIONAL_LOG2: ov = (int)div_floor128 (p->offset.v0, (__int128)1 << p->offset.v1); break;
    default: return -EINVAL;
    }
    raw64 += ov;
  }
  if (!has_scale || p->scale.ret < 0) {
    *out = (long long)(int)(raw64 * scale);
    return 0;
  }
  if (!model_multiply ((__int128)raw64 * scale, p->scale.ret, p->scale.v0, p->scale.v1, &r))
    return -EINVAL;
  *out = (long long)r;
  return 0;
}

static void test_convert (hegel_testcase * tc)
{
  struct prov_dev * p = prov_new ();
  struct iio_channel chan = { .indio_dev = &p->op.indio_dev, .channel = &p->chans[0] };
  int has_off = hegel_draw_bool (tc), has_scale = hegel_draw_bool (tc);
  int has_proc = hegel_draw_int (tc, 0, 3) == 0, has_raw = hegel_draw_int (tc, 0, 4) != 0;
  int raw = hegel_draw_int (tc, -(1 << 20), 1 << 20);
  unsigned scale = hegel_draw_int (tc, 0, 1) ? 1 : hegel_draw_int (tc, 0, 1024);
  int out = 0x5a5a5a5a, ret, v = 0, v2 = 0;
  long long want;
  int wret;
  char note[200];

  draw_script (tc, &p->offset, 1);
  draw_script (tc, &p->scale, 0);
  draw_script (tc, &p->processed, 0);
  p->raw.ret = IIO_VAL_INT;
  p->raw.v0 = raw;
  /* bits in different masks: iio_channel_has_info() ORs all four */
  if (has_raw) p->chans[0].info_mask_separate |= BIT (IIO_CHAN_INFO_RAW);
  if (has_off) p->chans[0].info_mask_shared_by_type |= BIT (IIO_CHAN_INFO_OFFSET);
  if (has_scale) p->chans[0].info_mask_shared_by_all |= BIT (IIO_CHAN_INFO_SCALE);
  if (has_proc) p->chans[0].info_mask_shared_by_dir |= BIT (IIO_CHAN_INFO_PROCESSED);
  snprintf (note, sizeof note,
            "raw %d scale %u off[%d] %d/%d,%d scale[%d] %d/%d,%d proc[%d] %d/%d,%d rawbit %d",
            raw, scale, has_off, p->offset.ret, p->offset.v0, p->offset.v1, has_scale,
            p->scale.ret, p->scale.v0, p->scale.v1, has_proc, p->processed.ret, p->processed.v0,
            p->processed.v1, has_raw);
  hegel_note (tc, note);

  /* convert */
  wret = model_convert (p, has_off, has_scale, raw, scale, &want);
  ret = iio_convert_raw_to_processed (&chan, raw, &out, scale);
  HEGEL_ASSERT (ret == wret, "convert returned %d, model %d", ret, wret);
  if (ret == 0 && want >= INT_MIN && want <= INT_MAX)
    HEGEL_ASSERT (out == want, "convert gave %d, model %lld", out, want);

  /* processed_scale */
  out = 0x5a5a5a5a;
  ret = iio_read_channel_processed_scale (&chan, &out, scale);
  if (has_proc) {
    __int128 r;
    if (p->processed.ret < 0) wret = p->processed.ret;
    else if (!model_multiply (scale, p->processed.ret, p->processed.v0, p->processed.v1, &r)) wret = -EINVAL;
    else { wret = 0; want = (long long)r; }
  } else if (!has_raw) {
    wret = -EINVAL;
  } else {
    wret = model_convert (p, has_off, has_scale, raw, scale, &want);
  }
  HEGEL_ASSERT (ret == wret, "processed_scale returned %d, model %d", ret, wret);
  if (ret == 0 && want >= INT_MIN && want <= INT_MAX)
    HEGEL_ASSERT (out == want, "processed_scale gave %d, model %lld", out, want);

  /* plain reads */
  ret = iio_read_channel_scale (&chan, &v, &v2);
  if (!has_scale) HEGEL_ASSERT (ret == -EINVAL, "scale read without the bit: %d", ret);
  else HEGEL_ASSERT (ret == p->scale.ret && (ret < 0 || (v == p->scale.v0 && v2 == p->scale.v1)),
                     "scale read: %d (%d, %d)", ret, v, v2);
  ret = iio_read_channel_raw (&chan, &v);
  if (!has_raw) HEGEL_ASSERT (ret == -EINVAL, "raw read without the bit: %d", ret);
  else HEGEL_ASSERT (ret == IIO_VAL_INT && v == raw, "raw read: %d %d", ret, v);
  free (p);
}

int main (void)
{
  hegel_run_test_n (test_convert, 3000);
  return 0;
}
