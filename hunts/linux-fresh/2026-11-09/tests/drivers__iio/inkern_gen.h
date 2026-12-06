/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared scaffolding for the inkern.c (in-kernel consumer API) tests.
** Pulls drivers/iio/inkern.c into this translation unit and defines the
** two industrialio-core.c symbols it references (iio_bus_type,
** do_iio_read_channel_label).  A fake provider device answers read_raw /
** read_avail from per-attribute scripts the test fills in.
**
** Include order: system headers, then this file. */
#ifndef INKERN_GEN_H
#define INKERN_GEN_H

#include "hegel_c.h"
#include <kshim.h>
#include <drivers/iio/inkern.c>

const struct bus_type iio_bus_type = { .name = "iio" };
ssize_t do_iio_read_channel_label (struct iio_dev * indio_dev, const struct iio_chan_spec * c,
                                   char * buf)
{
  return -EINVAL;
}

struct script { int ret, v0, v1; };

#define PROV_MAXCH 4
struct prov_dev {
  struct iio_dev_opaque op;
  struct iio_info info;
  struct iio_chan_spec chans[PROV_MAXCH];
  struct script raw, offset, scale, processed;
  int avail_ret, avail_type, avail_len;
  int avail_vals[16];
};

static struct prov_dev * prov_of (struct iio_dev * indio_dev)
{
  return container_of (to_iio_dev_opaque (indio_dev), struct prov_dev, op);
}

static int prov_read_raw (struct iio_dev * indio_dev, struct iio_chan_spec const * chan,
                          int * val, int * val2, long mask)
{
  struct prov_dev * p = prov_of (indio_dev);
  const struct script * s;
  switch (mask) {
  case IIO_CHAN_INFO_RAW: s = &p->raw; break;
  case IIO_CHAN_INFO_OFFSET: s = &p->offset; break;
  case IIO_CHAN_INFO_SCALE: s = &p->scale; break;
  case IIO_CHAN_INFO_PROCESSED: s = &p->processed; break;
  default: return -EINVAL;
  }
  *val = s->v0;
  *val2 = s->v1;
  return s->ret;
}

static int prov_read_avail (struct iio_dev * indio_dev, struct iio_chan_spec const * chan,
                            const int ** vals, int * type, int * length, long mask)
{
  struct prov_dev * p = prov_of (indio_dev);
  *vals = p->avail_vals;
  *type = p->avail_type;
  *length = p->avail_len;
  return p->avail_ret;
}

static struct prov_dev * prov_new (void)
{
  struct prov_dev * p = calloc (1, sizeof *p);
  if (!p) abort ();
  INIT_LIST_HEAD (&p->op.channel_attr_list);
  p->info.read_raw = prov_read_raw;
  p->info.read_avail = prov_read_avail;
  p->op.indio_dev.info = &p->info;
  p->op.indio_dev.channels = p->chans;
  p->op.indio_dev.num_channels = 1;
  return p;
}

/* exact trunc-toward-zero / floor helpers on 128-bit values */
static __int128 div_trunc128 (__int128 a, __int128 b) { return a / b; }
static __int128 div_floor128 (__int128 a, __int128 b)
{
  __int128 q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
  return q;
}
static int fits_int (__int128 v) { return v >= INT_MIN && v <= INT_MAX; }

/* the model of iio_multiply_value(): 1 + *out when defined, 0 if the type
** is not handled; *fits says whether the exact result fits in an int */
static int model_multiply (__int128 m, int type, int val, int val2, __int128 * out)
{
  switch (type) {
  case IIO_VAL_INT:
    *out = m * val;
    return 1;
  case IIO_VAL_INT_PLUS_MICRO:
  case IIO_VAL_INT_PLUS_NANO: {
    __int128 d = type == IIO_VAL_INT_PLUS_MICRO ? 1000000 : 1000000000;
    __int128 mag = (__int128)llabs ((long long)val) * d + llabs ((long long)val2);
    __int128 r = div_trunc128 (m * mag, d);
    *out = (val < 0 || val2 < 0) ? -r : r;
    return 1;
  }
  case IIO_VAL_FRACTIONAL:
    *out = div_trunc128 (m * val, val2);
    return 1;
  case IIO_VAL_FRACTIONAL_LOG2:
    *out = div_floor128 (m * val, (__int128)1 << val2);
    return 1;
  default:
    return 0;
  }
}

#endif /* INKERN_GEN_H */
