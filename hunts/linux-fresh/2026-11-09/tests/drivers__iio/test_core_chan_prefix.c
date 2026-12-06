/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model: __iio_chan_prefix_emit() builds the sysfs name prefix of a channel
** attribute (Documentation/ABI/testing/sysfs-bus-iio):
**   IIO_SEPARATE        {in|out}_<type>[<chan>][-<type><chan2>][_<mod>][_<ext>]
**   IIO_SHARED_BY_TYPE  {in|out}_<type>[-<type>]
**   IIO_SHARED_BY_DIR   {in|out}
**   IIO_SHARED_BY_ALL   ""
** -EINVAL for a separate differential channel that is not indexed or is
** modified; -EOVERFLOW when the name does not fit in len (with its NUL);
** else the length, the name in buf.  Also: every enum iio_chan_type,
** iio_modifier (but IIO_NO_MOD) and iio_chan_info_enum value has a name. */
#include <stdlib.h>
#include <string.h>
#include "core_gen.h"

static void test_prefix (hegel_testcase * tc)
{
  struct iio_chan_spec * ch = hegel_alloc (tc, sizeof *ch);
  struct device dev = { 0 };
  int shared = hegel_draw_int (tc, IIO_SEPARATE, IIO_SHARED_BY_ALL);
  size_t len = hegel_draw_int (tc, 0, 1) ? (size_t)hegel_draw_int (tc, 0, 40) : NAME_MAX + 1;
  char * buf = hegel_alloc (tc, len + 1);
  char ext[80], want[512];
  const char * type, * dir;
  int el, o = 0, bad = 0;
  ssize_t ret;
  char note[160];

  ch->type = hegel_draw_int (tc, IIO_VOLTAGE, IIO_FREQUENCY);
  ch->output = hegel_draw_bool (tc);
  ch->indexed = hegel_draw_bool (tc);
  ch->modified = hegel_draw_bool (tc);
  ch->differential = hegel_draw_int (tc, 0, 3) == 0;
  ch->channel = hegel_draw_int (tc, 0, 1) ? hegel_draw_int (tc, 0, 15) : hegel_draw_int (tc, -1, INT_MAX);
  ch->channel2 = (ch->modified && !ch->differential) ? hegel_draw_int (tc, IIO_MOD_X, IIO_MOD_QUATERNION_AXIS)
                                                    : hegel_draw_int (tc, 0, 1000);
  el = hegel_draw_int (tc, -1, 70);
  if (el >= 0) {
    for (int i = 0; i < el; i++) ext[i] = 'a' + hegel_draw_int (tc, 0, 25);
    ext[el] = '\0';
    ch->extend_name = ext;
  }
  if (ch->differential && ch->modified && shared == IIO_SEPARATE)
    ch->channel2 = hegel_draw_int (tc, 0, 1000);

  type = iio_chan_type_name_spec[ch->type];
  dir = ch->output ? "out" : "in";
  HEGEL_ASSERT (type != NULL, "channel type %d has no name", ch->type);
  switch (shared) {
  case IIO_SHARED_BY_ALL: break;
  case IIO_SHARED_BY_DIR: o = snprintf (want, sizeof want, "%s", dir); break;
  case IIO_SHARED_BY_TYPE:
    o = snprintf (want, sizeof want, "%s_%s%s%s", dir, type, ch->differential ? "-" : "",
                  ch->differential ? type : "");
    break;
  default:
    if (ch->differential && (!ch->indexed || ch->modified)) { bad = 1; break; }
    o = snprintf (want, sizeof want, "%s_%s", dir, type);
    if (ch->indexed) o += snprintf (want + o, sizeof want - o, "%d", ch->channel);
    if (ch->differential) o += snprintf (want + o, sizeof want - o, "-%s%d", type, ch->channel2);
    if (ch->modified) {
      HEGEL_ASSERT (iio_modifier_names[ch->channel2] != NULL, "modifier %d has no name",
                    ch->channel2);
      o += snprintf (want + o, sizeof want - o, "_%s", iio_modifier_names[ch->channel2]);
    }
    if (ch->extend_name) o += snprintf (want + o, sizeof want - o, "_%s", ch->extend_name);
  }
  snprintf (note, sizeof note, "shared %d len %zu want %s\"%s\"", shared, len, bad ? "EINVAL " : "",
            bad ? "" : want);
  hegel_note (tc, note);

  ret = __iio_chan_prefix_emit (&dev, ch, shared, buf, len);
  if (bad)
    HEGEL_ASSERT (ret == -EINVAL, "bad differential channel: ret %zd", ret);
  else if (o > 0 && (size_t)o >= len)
    HEGEL_ASSERT (ret == -EOVERFLOW, "\"%s\" (%d chars) in %zu bytes: ret %zd", want, o, len, ret);
  else {
    HEGEL_ASSERT (ret == o, "\"%s\": ret %zd want %d", want, ret, o);
    HEGEL_ASSERT (o == 0 || strcmp (buf, want) == 0, "got \"%s\" want \"%s\"", buf, want);
  }
}

static void test_tables (hegel_testcase * tc)
{
  int t = hegel_draw_int (tc, IIO_VOLTAGE, IIO_FREQUENCY);
  int m = hegel_draw_int (tc, IIO_MOD_X, IIO_MOD_QUATERNION_AXIS);
  int i = hegel_draw_int (tc, IIO_CHAN_INFO_RAW, IIO_CHAN_INFO_POWERFACTOR);
  HEGEL_ASSERT (ARRAY_SIZE (iio_chan_type_name_spec) == IIO_FREQUENCY + 1,
                "type table has %zu entries", ARRAY_SIZE (iio_chan_type_name_spec));
  HEGEL_ASSERT (ARRAY_SIZE (iio_modifier_names) == IIO_MOD_QUATERNION_AXIS + 1,
                "modifier table has %zu entries", ARRAY_SIZE (iio_modifier_names));
  HEGEL_ASSERT (ARRAY_SIZE (iio_chan_info_postfix) == IIO_CHAN_INFO_POWERFACTOR + 1,
                "info postfix table has %zu entries", ARRAY_SIZE (iio_chan_info_postfix));
  HEGEL_ASSERT (iio_chan_type_name_spec[t] && *iio_chan_type_name_spec[t], "type %d unnamed", t);
  HEGEL_ASSERT (iio_modifier_names[m] && *iio_modifier_names[m], "modifier %d unnamed", m);
  HEGEL_ASSERT (iio_chan_info_postfix[i] && *iio_chan_info_postfix[i], "info %d unnamed", i);
}

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_tables, 300);
  r |= hegel_run_test_result_n (test_prefix, 2000);
  return r;
}
