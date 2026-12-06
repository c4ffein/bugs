/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Differential: iio_format_value() -- the text every IIO sysfs attribute
** read shows -- against an independent decimal model of each IIO_VAL_*:
**   INT                 "%d"
**   INT_PLUS_MICRO/NANO sign * (|val| + |val2| / 10^6 or 10^9), negative
**   (+ _MICRO_DB " dB") when either part is negative (the convention
**                       iio_multiply_value() also uses)
**   FRACTIONAL          val / val2, truncated toward zero, 9 decimals
**   FRACTIONAL_LOG2     val / 2^val2, truncated toward zero, 9 decimals
**   INT_MULTIPLE        "%d " per value
**   INT_64              the s64 iio_val_s64_compose() builds, "%lld"
**   DECIMAL64_MILLI..FEMTO  the composed s64 / 10^scale, exact
**   CHAR                one character
** each followed by "\n", the return value being the length.
** Domain: what a driver can return (|val2| < 10^digits for the INT_PLUS
** forms, val2 != 0 for FRACTIONAL, 0 <= val2 <= 62 for LOG2); val ==
** INT_MIN is left out of the INT_PLUS / FRACTIONAL forms (abs(INT_MIN)
** and INT_MIN / -1 are their own corner). */
#include <stdlib.h>
#include <string.h>
#include "core_gen.h"

static int draw_val (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0: return hegel_draw_int (tc, -10, 10);
  case 1: return hegel_draw_int (tc, -100000, 100000);
  default: return hegel_draw_int (tc, INT_MIN + 1, INT_MAX);
  }
}

static void test_format (hegel_testcase * tc)
{
  static const int types[] = {
    IIO_VAL_INT, IIO_VAL_INT_PLUS_MICRO, IIO_VAL_INT_PLUS_NANO, IIO_VAL_INT_PLUS_MICRO_DB,
    IIO_VAL_FRACTIONAL, IIO_VAL_FRACTIONAL_LOG2, IIO_VAL_INT_MULTIPLE, IIO_VAL_INT_64,
    IIO_VAL_DECIMAL64_MILLI, IIO_VAL_DECIMAL64_MICRO, IIO_VAL_DECIMAL64_NANO,
    IIO_VAL_DECIMAL64_PICO, IIO_VAL_DECIMAL64_FEMTO, IIO_VAL_CHAR,
  };
  int type = types[hegel_draw_int (tc, 0, (int)ARRAY_SIZE (types) - 1)];
  int vals[INDIO_MAX_RAW_ELEMENTS] = { 0 };
  int size = 2;
  char want[256], note[160];
  char * buf = page_buf ();
  ssize_t ret;

  switch (type) {
  case IIO_VAL_INT:
    vals[0] = hegel_draw_int (tc, INT_MIN, INT_MAX);
    snprintf (want, sizeof want, "%d", vals[0]);
    break;
  case IIO_VAL_INT_PLUS_MICRO:
  case IIO_VAL_INT_PLUS_MICRO_DB:
  case IIO_VAL_INT_PLUS_NANO: {
    int digits = type == IIO_VAL_INT_PLUS_NANO ? 9 : 6;
    int lim = digits == 9 ? 999999999 : 999999;
    vals[0] = draw_val (tc);
    vals[1] = hegel_draw_int (tc, 0, 1) ? hegel_draw_int (tc, -lim, lim) : hegel_draw_int (tc, -9, 9);
    model_int_plus (want, sizeof want, vals[0], vals[1], digits,
                    type == IIO_VAL_INT_PLUS_MICRO_DB ? " dB" : "");
    break;
  }
  case IIO_VAL_FRACTIONAL:
    vals[0] = draw_val (tc);
    vals[1] = draw_val (tc);
    hegel_assume (tc, vals[1] != 0);
    model_nano_fixed (want, sizeof want, ((long long)vals[0] * 1000000000LL) / vals[1]);
    break;
  case IIO_VAL_FRACTIONAL_LOG2:
    vals[0] = hegel_draw_int (tc, INT_MIN, INT_MAX);
    vals[1] = hegel_draw_int (tc, 0, 62);
    model_nano_fixed (want, sizeof want, ((long long)vals[0] * 1000000000LL) / (1LL << vals[1]));
    break;
  case IIO_VAL_INT_MULTIPLE: {
    int o = 0;
    size = hegel_draw_int (tc, 0, INDIO_MAX_RAW_ELEMENTS);
    want[0] = '\0';
    for (int i = 0; i < size; i++) {
      vals[i] = hegel_draw_int (tc, INT_MIN, INT_MAX);
      o += snprintf (want + o, sizeof want - o, "%d ", vals[i]);
    }
    break;
  }
  case IIO_VAL_INT_64:
    vals[0] = hegel_draw_int (tc, INT_MIN, INT_MAX);
    vals[1] = hegel_draw_int (tc, INT_MIN, INT_MAX);
    snprintf (want, sizeof want, "%lld", compose64 (vals[0], vals[1]));
    break;
  case IIO_VAL_CHAR:
    vals[0] = hegel_draw_int (tc, 32, 126);
    snprintf (want, sizeof want, "%c", vals[0]);
    break;
  default: {                                  /* DECIMAL64_* */
    int scale = type - IIO_VAL_DECIMAL64_BASE;
    if (hegel_draw_int (tc, 0, 2)) {
      long long x = hegel_draw_i64 (tc, INT64_MIN, INT64_MAX);
      if (hegel_draw_int (tc, 0, 1)) x = hegel_draw_i64 (tc, -2000000000000000LL, 2000000000000000LL);
      vals[0] = (int)(unsigned)((unsigned long long)x & 0xffffffffULL);
      vals[1] = (int)(unsigned)((unsigned long long)x >> 32);
    } else {
      vals[0] = hegel_draw_int (tc, INT_MIN, INT_MAX);
      vals[1] = hegel_draw_int (tc, -1, 0);
    }
    model_dec64 (want, sizeof want, compose64 (vals[0], vals[1]), scale);
    break;
  }
  }
  strcat (want, "\n");
  snprintf (note, sizeof note, "type %d vals %d %d %d %d size %d", type, vals[0], vals[1], vals[2],
            vals[3], size);
  hegel_note (tc, note);

  ret = iio_format_value (buf, type, size, vals);
  HEGEL_ASSERT (ret == (ssize_t)strlen (want), "type %d: returned %zd, want %zu (\"%s\")", type,
                ret, strlen (want), want);
  HEGEL_ASSERT (memcmp (buf, want, strlen (want)) == 0, "type %d: printed \"%.*s\", want \"%s\"",
                type, (int)(ret > 0 && ret < 200 ? ret : 0), buf, want);
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_format, 3000);
  return 0;
}
