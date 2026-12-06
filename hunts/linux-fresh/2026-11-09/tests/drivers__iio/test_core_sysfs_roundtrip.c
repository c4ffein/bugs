/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Round-trip through the real sysfs handlers: what iio_read_channel_info()
** shows for a value the driver returns, written back unchanged with
** iio_write_channel_info() ("cat x > x"), reaches write_raw() as the same
** value.  Covers every type with a write form: INT (kstrtoint),
** INT_PLUS_MICRO / _MICRO_DB / _NANO (__iio_str_to_fixpoint, compared by
** value: sign * (|val| + |val2|/10^d)), INT_64 (kstrtoll), DECIMAL64_*
** (kstrtodec64, new in this release), CHAR (sscanf %c, printable ASCII).
** Also INT_PLUS_MICRO with no write_raw_get_fmt (the default parse).
** val == INT_MIN is left out of the INT_PLUS forms (see
** test_core_format_value.c). */
#include <stdlib.h>
#include <string.h>
#include "core_gen.h"

static void test_roundtrip (hegel_testcase * tc)
{
  static const int types[] = {
    IIO_VAL_INT, IIO_VAL_INT_PLUS_MICRO, IIO_VAL_INT_PLUS_NANO, IIO_VAL_INT_PLUS_MICRO_DB,
    IIO_VAL_INT_64, IIO_VAL_DECIMAL64_MILLI, IIO_VAL_DECIMAL64_MICRO, IIO_VAL_DECIMAL64_NANO,
    IIO_VAL_DECIMAL64_PICO, IIO_VAL_DECIMAL64_FEMTO, IIO_VAL_CHAR, -1 /* MICRO, default fmt */,
  };
  int t = types[hegel_draw_int (tc, 0, (int)ARRAY_SIZE (types) - 1)];
  int type = t < 0 ? IIO_VAL_INT_PLUS_MICRO : t;
  struct fake_dev * f = fake_new (t >= 0);
  struct device * dev = &f->op.indio_dev.dev;
  char * buf = page_buf ();
  ssize_t len, wret;
  char note[200];

  switch (type) {
  case IIO_VAL_INT:
    f->rv0 = hegel_draw_int (tc, INT_MIN, INT_MAX);
    break;
  case IIO_VAL_INT_PLUS_MICRO:
  case IIO_VAL_INT_PLUS_MICRO_DB:
  case IIO_VAL_INT_PLUS_NANO: {
    int lim = type == IIO_VAL_INT_PLUS_NANO ? 999999999 : 999999;
    f->rv0 = hegel_draw_int (tc, 0, 1) ? hegel_draw_int (tc, -1000, 1000)
                                       : hegel_draw_int (tc, INT_MIN + 1, INT_MAX);
    f->rv1 = hegel_draw_int (tc, -lim, lim);
    break;
  }
  case IIO_VAL_CHAR:
    f->rv0 = hegel_draw_int (tc, 32, 126);
    break;
  default: {                                   /* INT_64, DECIMAL64_* */
    long long x = hegel_draw_int (tc, 0, 1) ? hegel_draw_i64 (tc, INT64_MIN, INT64_MAX)
                                            : hegel_draw_i64 (tc, -100000, 100000);
    f->rv0 = (int)(unsigned)((unsigned long long)x & 0xffffffffULL);
    f->rv1 = (int)(unsigned)((unsigned long long)x >> 32);
    break;
  }
  }
  f->rtype = type;
  f->wtype = type;

  len = iio_read_channel_info (dev, &f->attr.dev_attr, buf);
  snprintf (note, sizeof note, "type %d (fmt %s) vals %d %d -> \"%.*s\"", type,
            t < 0 ? "default" : "explicit", f->rv0, f->rv1,
            (int)(len > 0 && len < 100 ? len : 0), buf);
  hegel_note (tc, note);
  HEGEL_ASSERT (len > 0 && len < (ssize_t)PAGE_SIZE && buf[len - 1] == '\n',
                "read returned %zd", len);
  buf[len] = '\0';

  wret = iio_write_channel_info (dev, &f->attr.dev_attr, buf, len);
  HEGEL_ASSERT (wret == len, "writing back \"%.*s\" returned %zd", (int)len - 1, buf, wret);
  HEGEL_ASSERT (f->wcalls == 1, "write_raw called %d times", f->wcalls);

  switch (type) {
  case IIO_VAL_INT:
  case IIO_VAL_CHAR:
    HEGEL_ASSERT (f->wv0 == f->rv0, "wrote %d, read %d", f->wv0, f->rv0);
    break;
  case IIO_VAL_INT_PLUS_MICRO:
  case IIO_VAL_INT_PLUS_MICRO_DB:
  case IIO_VAL_INT_PLUS_NANO: {
    int d = type == IIO_VAL_INT_PLUS_NANO ? 9 : 6;
    HEGEL_ASSERT (int_plus_units (f->wv0, f->wv1, d) == int_plus_units (f->rv0, f->rv1, d),
                  "read (%d, %d) shown as \"%.*s\", written back as (%d, %d)", f->rv0, f->rv1,
                  (int)len - 1, buf, f->wv0, f->wv1);
    break;
  }
  default:
    HEGEL_ASSERT (compose64 (f->wv0, f->wv1) == compose64 (f->rv0, f->rv1),
                  "64-bit value %lld shown as \"%.*s\", written back as %lld",
                  compose64 (f->rv0, f->rv1), (int)len - 1, buf, compose64 (f->wv0, f->wv1));
    break;
  }
  free (buf);
  free (f);
}

int main (void)
{
  hegel_run_test_n (test_roundtrip, 3000);
  return 0;
}
