/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model: the IIO_ENUM ext_info helpers on item tables with holes (NULL
** entries, as designated initializers leave them):
**   iio_enum_available_read(): the non-NULL items, space separated, the
**     last space replaced by "\n"; 0 for an empty table
**   iio_enum_read(): "<item>\n" for get()'s index, -EINVAL when the index
**     is out of range or names a hole, get()'s error passed through
**   iio_enum_write(): set() gets the index of the matching item (a
**     trailing newline allowed), -EINVAL when none matches; returns len
**
**   run 1: at least one named item                         -> green
**   run 2: num_items > 0 but every item NULL
**     Suspect: iio_enum_available_read() then writes buf[len - 1] with
**     len == 0 (a size_t): an out-of-bounds write far before the page.
**     Expected red (ASan). */
#include <stdlib.h>
#include <string.h>
#include "core_gen.h"

static int g_get_ret, g_set_calls, g_set_idx;
static int enum_get (struct iio_dev * d, const struct iio_chan_spec * c) { return g_get_ret; }
static int enum_set (struct iio_dev * d, const struct iio_chan_spec * c, unsigned int i)
{
  g_set_calls++;
  g_set_idx = (int)i;
  return 0;
}

static void check (hegel_testcase * tc, int all_null)
{
  static const char * pool[] = { "off", "on", "auto", "low", "high", "1x", "2x", "normal" };
  struct fake_dev * f = fake_new (1);
  struct iio_dev * indio_dev = &f->op.indio_dev;
  int n = hegel_draw_int (tc, 1, 8);
  const char ** items = hegel_alloc (tc, sizeof (char *) * n);
  struct iio_enum e = { 0 };
  char * buf = page_buf ();
  char want[256], in[32], note[128];
  int wl = 0, any = 0, idx, match = -1;
  ssize_t ret;

  for (int i = 0; i < n; i++) {
    items[i] = (all_null || hegel_draw_int (tc, 0, 3) == 0) ? NULL : pool[i];
    if (items[i]) { wl += sprintf (want + wl, "%s ", items[i]); any = 1; }
  }
  if (!all_null && !any) { items[0] = pool[0]; wl = sprintf (want, "%s ", pool[0]); }
  if (wl) want[wl - 1] = '\n';
  want[wl] = '\0';
  e.items = items;
  e.num_items = n;
  e.get = enum_get;
  e.set = enum_set;
  snprintf (note, sizeof note, "%d items, available \"%s\"", n, want);
  hegel_note (tc, note);

  ret = iio_enum_available_read (indio_dev, (uintptr_t)&e, &f->chan, buf);
  HEGEL_ASSERT (ret == wl && memcmp (buf, want, wl) == 0, "available: ret %zd, want %d \"%s\"",
                ret, wl, want);
  if (all_null) { free (buf); free (f); return; }

  /* read */
  idx = hegel_draw_int (tc, -2, n + 1);
  g_get_ret = idx;
  ret = iio_enum_read (indio_dev, (uintptr_t)&e, &f->chan, buf);
  if (idx < 0)
    HEGEL_ASSERT (ret == idx, "get() error %d returned as %zd", idx, ret);
  else if (idx >= n || !items[idx])
    HEGEL_ASSERT (ret == -EINVAL, "index %d (hole/out of range) read as %zd", idx, ret);
  else
    HEGEL_ASSERT (ret == (ssize_t)strlen (items[idx]) + 1 && memcmp (buf, items[idx], ret - 1) == 0
                  && buf[ret - 1] == '\n', "index %d: ret %zd", idx, ret);

  /* write */
  {
    int pick = hegel_draw_int (tc, 0, 7);
    int nl = hegel_draw_bool (tc);
    snprintf (in, sizeof in, "%s%s", pool[pick], nl ? "\n" : "");
    for (int i = 0; i < n && match < 0; i++)
      if (items[i] && strcmp (items[i], pool[pick]) == 0) match = i;
    g_set_calls = 0;
    ret = iio_enum_write (indio_dev, (uintptr_t)&e, &f->chan, in, strlen (in));
    if (match < 0)
      HEGEL_ASSERT (ret == -EINVAL && g_set_calls == 0, "write \"%s\" (no item): ret %zd", pool[pick], ret);
    else
      HEGEL_ASSERT (ret == (ssize_t)strlen (in) && g_set_calls == 1 && g_set_idx == match,
                    "write \"%s\": ret %zd set(%d) x%d, want index %d", pool[pick], ret, g_set_idx,
                    g_set_calls, match);
  }
  free (buf);
  free (f);
}

static void test_holes (hegel_testcase * tc) { check (tc, 0); }
static void test_all_null (hegel_testcase * tc) { check (tc, 1); }

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_holes, 1000);
  r |= hegel_run_test_result_n (test_all_null, 100);
  return r;
}
