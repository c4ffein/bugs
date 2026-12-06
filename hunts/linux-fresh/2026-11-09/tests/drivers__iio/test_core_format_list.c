/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model: iio_format_avail_list() / iio_format_avail_range() -- the
** *_available attributes -- print the values (one per item for INT and
** CHAR, a (val, val2) pair otherwise; a trailing odd int is ignored)
** separated by single spaces, wrapped in "" / "[...]", plus "\n".
** iio_format_list() returns -EFBIG when the text does not fit the page.
**
**   run 1: short lists (always fit)                         -> exact, green
**   run 2: long lists: the result is the exact text or -EFBIG
**     Suspect: the -EFBIG checks ("if (len >= PAGE_SIZE)") can never fire:
**     sysfs_emit_at() clamps each write to the space left, so len stops at
**     PAGE_SIZE - 1; the list is silently cut and loses its "]" and "\n".
**     Expected red. */
#include <stdlib.h>
#include <string.h>
#include "core_gen.h"

static int fmt_item (char * out, size_t n, int type, const int * v)
{
  switch (type) {
  case IIO_VAL_INT:
    return snprintf (out, n, "%d", v[0]);
  case IIO_VAL_CHAR:
    return snprintf (out, n, "%c", (char)v[0]);
  case IIO_VAL_INT_PLUS_MICRO:
    model_int_plus (out, n, v[0], v[1], 6, "");
    return (int)strlen (out);
  case IIO_VAL_INT_PLUS_NANO:
    model_int_plus (out, n, v[0], v[1], 9, "");
    return (int)strlen (out);
  default:                                    /* FRACTIONAL */
    model_nano_fixed (out, n, ((long long)v[0] * 1000000000LL) / v[1]);
    return (int)strlen (out);
  }
}

static void check (hegel_testcase * tc, int long_list)
{
  static const int types[] = { IIO_VAL_INT, IIO_VAL_CHAR, IIO_VAL_INT_PLUS_MICRO,
                               IIO_VAL_INT_PLUS_NANO, IIO_VAL_FRACTIONAL };
  int type = types[hegel_draw_int (tc, 0, 4)];
  int range = hegel_draw_bool (tc);
  int stride = (type == IIO_VAL_INT || type == IIO_VAL_CHAR) ? 1 : 2;
  int length = range ? (type == IIO_VAL_INT ? 3 : 6)
                     : (long_list ? hegel_draw_int (tc, 100, 1200) : hegel_draw_int (tc, 0, 50));
  int * vals = hegel_alloc (tc, sizeof (int) * (length + 1));
  size_t wcap = 64 * (size_t)(length + 2);
  char * want = hegel_alloc (tc, wcap);
  char * buf = page_buf ();
  size_t wl = 0;
  ssize_t ret;
  char note[96];

  for (int i = 0; i < length; i++) {
    if (type == IIO_VAL_CHAR) vals[i] = hegel_draw_int (tc, 33, 126);
    else if (type == IIO_VAL_INT_PLUS_MICRO && (i & 1)) vals[i] = hegel_draw_int (tc, -999999, 999999);
    else if (type == IIO_VAL_INT_PLUS_NANO && (i & 1)) vals[i] = hegel_draw_int (tc, -999999999, 999999999);
    else if (type == IIO_VAL_FRACTIONAL && (i & 1)) {
      vals[i] = hegel_draw_int (tc, 1, INT_MAX);
      if (hegel_draw_bool (tc)) vals[i] = -vals[i];
    } else vals[i] = hegel_draw_int (tc, INT_MIN + 1, INT_MAX);
  }

  if (range) want[wl++] = '[';
  for (int i = 0; i <= length - stride; i += stride) {
    if (i) want[wl++] = ' ';
    wl += fmt_item (want + wl, wcap - wl, type, &vals[i]);
  }
  if (range) want[wl++] = ']';
  want[wl++] = '\n';
  want[wl] = '\0';
  snprintf (note, sizeof note, "type %d %s length %d -> %zu chars", type, range ? "range" : "list",
            length, wl);
  hegel_note (tc, note);

  ret = range ? iio_format_avail_range (buf, vals, type) : iio_format_avail_list (buf, vals, type, length);
  if (wl < PAGE_SIZE) {
    HEGEL_ASSERT (ret == (ssize_t)wl && memcmp (buf, want, wl) == 0,
                  "returned %zd, want %zu: got \"%.60s\" want \"%.60s\"", ret, wl, buf, want);
  } else {
    HEGEL_ASSERT (ret == -EFBIG || (ret == (ssize_t)wl && memcmp (buf, want, wl) == 0),
                  "a %zu-char list (page is %lu) returned %zd, last chars \"%.20s\"", wl,
                  PAGE_SIZE, ret, ret > 20 && ret <= (ssize_t)PAGE_SIZE ? buf + ret - 20 : "");
  }
  free (buf);
}

static void test_short (hegel_testcase * tc) { check (tc, 0); }
static void test_long (hegel_testcase * tc) { check (tc, 1); }

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_short, 1500);
  r |= hegel_run_test_result_n (test_long, 300);
  return r;
}
