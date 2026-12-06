/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract: a sysfs write that holds no number at all -- "\n" (what
** `echo > in_voltage0_scale` sends), "-", ".", "+.\n", " dB" -- is
** rejected by iio_write_channel_info() and never reaches the driver's
** write_raw(), whatever the attribute's format.  For IIO_VAL_INT
** attributes kstrtoint() already returns -EINVAL on such input.
**
** Suspect: __iio_str_to_fixpoint() starts from i = f = 0 and accepts any
** string made only of a sign, one '.', a trailing '\n' and (for dB
** attributes) the dB suffix, returning 0 with value 0 -- so an empty
** write sets a fixed-point attribute (scale, sampling frequency,
** calibbias, ...) to 0.  Expected red for the INT_PLUS_* formats. */
#include <stdlib.h>
#include <string.h>
#include "core_gen.h"

static void test_nodigits (hegel_testcase * tc)
{
  static const int types[] = {
    IIO_VAL_INT, IIO_VAL_INT_PLUS_MICRO, IIO_VAL_INT_PLUS_NANO, IIO_VAL_INT_PLUS_MICRO_DB,
    IIO_VAL_INT_64, IIO_VAL_DECIMAL64_MICRO,
  };
  int type = types[hegel_draw_int (tc, 0, (int)ARRAY_SIZE (types) - 1)];
  struct fake_dev * f = fake_new (1);
  char s[16], note[64];
  int o = 0;
  ssize_t ret;
  int sign = hegel_draw_int (tc, 0, 2), dot = hegel_draw_bool (tc);
  int sfx = type == IIO_VAL_INT_PLUS_MICRO_DB ? hegel_draw_int (tc, 0, 2) : 0;
  int nl = hegel_draw_bool (tc);

  if (sign == 1) s[o++] = '-';
  if (sign == 2) s[o++] = '+';
  if (dot) s[o++] = '.';
  if (sfx == 1) { memcpy (s + o, " dB", 3); o += 3; }
  if (sfx == 2) { memcpy (s + o, "dB", 2); o += 2; }
  if (nl) s[o++] = '\n';
  s[o] = '\0';
  hegel_assume (tc, o > 0);          /* sysfs never calls store() with 0 bytes */
  f->wtype = type;
  snprintf (note, sizeof note, "type %d input \"%s\"", type, s);
  hegel_note (tc, note);

  ret = iio_write_channel_info (&f->op.indio_dev.dev, &f->attr.dev_attr, s, o);
  HEGEL_ASSERT (ret < 0 && f->wcalls == 0,
                "type %d: input \"%s\" with no digits returned %zd and wrote (%d, %d) %d time(s)",
                type, s, ret, f->wv0, f->wv1, f->wcalls);
  free (f);
}

int main (void)
{
  hegel_run_test_n (test_nodigits, 500);
  return 0;
}
