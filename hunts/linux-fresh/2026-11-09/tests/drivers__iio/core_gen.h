/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared scaffolding for the industrialio-core.c tests.
**
** Pulls lib/kstrtox.c (the real kstrtoint / kstrtoll / kstrtodec64 the
** sysfs write path calls) and drivers/iio/industrialio-core.c into this
** translation unit, then supplies the four industrialio-event.c hooks
** core.c references.  Also: page-aligned sysfs buffers, a fake IIO device
** whose read_raw / write_raw are scripted by the test, and an independent
** decimal model of every IIO_VAL_* text form.
**
** Include order: system headers, then this file. */
#ifndef CORE_GEN_H
#define CORE_GEN_H

#include "hegel_c.h"
#include <kshim.h>
#include <lib/kstrtox.c>
#include <drivers/iio/industrialio-core.c>

/* industrialio-event.c is not compiled in: no event interface */
bool iio_event_enabled (const struct iio_event_interface * ev_int) { return false; }
int iio_device_register_eventset (struct iio_dev * indio_dev) { return 0; }
void iio_device_unregister_eventset (struct iio_dev * indio_dev) { }
void iio_device_wakeup_eventset (struct iio_dev * indio_dev) { }

/* ---- a PAGE_SIZE, page-aligned sysfs buffer (sysfs_emit's contract) ---- */
static char * page_buf (void)
{
  char * b = aligned_alloc (PAGE_SIZE, PAGE_SIZE);
  if (!b) abort ();
  memset (b, 0x5a, PAGE_SIZE);
  return b;
}

/* ---- fake device ---- */
struct fake_dev {
  struct iio_dev_opaque op;          /* indio_dev inside, as iio_device_alloc lays it out */
  struct iio_info info;
  struct iio_chan_spec chan;
  struct iio_dev_attr attr;
  int rtype, rv0, rv1;               /* what read_raw returns */
  int wtype;                         /* what write_raw_get_fmt returns */
  int wcalls, wv0, wv1;              /* what write_raw received */
};

static struct fake_dev * fake_of (struct iio_dev * indio_dev)
{
  struct iio_dev_opaque * op = to_iio_dev_opaque (indio_dev);
  return container_of (op, struct fake_dev, op);
}

static int fake_read_raw (struct iio_dev * indio_dev, struct iio_chan_spec const * chan,
                          int * val, int * val2, long mask)
{
  struct fake_dev * f = fake_of (indio_dev);
  *val = f->rv0;
  *val2 = f->rv1;
  return f->rtype;
}

static int fake_write_raw_get_fmt (struct iio_dev * indio_dev, struct iio_chan_spec const * chan,
                                   long mask)
{
  return fake_of (indio_dev)->wtype;
}

static int fake_write_raw (struct iio_dev * indio_dev, struct iio_chan_spec const * chan,
                           int val, int val2, long mask)
{
  struct fake_dev * f = fake_of (indio_dev);
  f->wcalls++;
  f->wv0 = val;
  f->wv1 = val2;
  return 0;
}

static struct fake_dev * fake_new (int with_get_fmt)
{
  struct fake_dev * f = calloc (1, sizeof *f);
  if (!f) abort ();
  INIT_LIST_HEAD (&f->op.channel_attr_list);
  INIT_LIST_HEAD (&f->op.buffer_list);
  INIT_LIST_HEAD (&f->op.ioctl_handlers);
  f->info.read_raw = fake_read_raw;
  f->info.write_raw = fake_write_raw;
  if (with_get_fmt)
    f->info.write_raw_get_fmt = fake_write_raw_get_fmt;
  f->op.indio_dev.info = &f->info;
  f->chan.type = IIO_VOLTAGE;
  f->attr.c = &f->chan;
  f->attr.address = IIO_CHAN_INFO_SCALE;
  return f;
}

/* ---- independent decimal model of the IIO_VAL_* text forms ---- */
/* sign * (|v0| + |v1| / 10^digits), negative when either part is negative */
static void model_int_plus (char * out, size_t n, int v0, int v1, int digits, const char * sfx)
{
  int neg = v0 < 0 || v1 < 0;
  unsigned long long a0 = v0 < 0 ? 0ULL - (unsigned long long)(long long)v0 : (unsigned long long)v0;
  unsigned long long a1 = v1 < 0 ? 0ULL - (unsigned long long)(long long)v1 : (unsigned long long)v1;
  snprintf (out, n, "%s%llu.%0*llu%s", neg ? "-" : "", a0, digits, a1, sfx);
}

/* q = value * 1e9 truncated toward zero, printed as [-]int.9digits */
static void model_nano_fixed (char * out, size_t n, long long q)
{
  unsigned long long a = q < 0 ? 0ULL - (unsigned long long)q : (unsigned long long)q;
  snprintf (out, n, "%s%llu.%09llu", q < 0 ? "-" : "", a / 1000000000ULL, a % 1000000000ULL);
}

static void model_dec64 (char * out, size_t n, long long x, int scale)
{
  unsigned long long a = x < 0 ? 0ULL - (unsigned long long)x : (unsigned long long)x;
  unsigned long long p = 1;
  for (int i = 0; i < scale; i++) p *= 10;
  snprintf (out, n, "%s%llu.%0*llu", x < 0 ? "-" : "", a / p, scale, a % p);
}

static long long compose64 (int v0, int v1)
{
  return (long long)(((unsigned long long)(unsigned)v1 << 32) | (unsigned)v0);
}

/* the value a (v0, v1) pair denotes, in 10^-digits units */
static long long int_plus_units (int v0, int v1, int digits)
{
  long long p = 1;
  for (int i = 0; i < digits; i++) p *= 10;
  long long m = llabs ((long long)v0) * p + llabs ((long long)v1);
  return (v0 < 0 || v1 < 0) ? -m : m;
}

#endif /* CORE_GEN_H */
