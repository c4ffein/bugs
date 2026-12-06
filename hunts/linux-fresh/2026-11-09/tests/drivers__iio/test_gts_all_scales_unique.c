/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property: iio_gts_all_avail_scales() lists "all the unique scales that
** any combination of supported gains and times can provide"
** (do_combined_scaletable's comment) -- no scale appears twice, even when
** two distinct total gains floor to the same nano-scale.
**
** Suspect: do_combined_scaletable() memcpy()s the last per-time table in
** whole and only dedups candidates from the other tables, so two gains of
** the last integration time with equal floored scales (max/T1 and max/T2
** with the same floor, i.e. T^2 > max roughly) stay duplicated. */
#include <stdlib.h>
#include "gts_gen.h"

static void test_unique (hegel_testcase * tc)
{
  struct gts_cfg * c = hegel_alloc (tc, sizeof *c);
  struct iio_gts gts;
  const int * vals;
  int type, len, ret;

  gts_gen_cfg (tc, c, 1, GTS_MAXG, 1, GTS_MAXT);
  gts_note_cfg (tc, c);
  ret = gts_init (c, &gts);
  HEGEL_ASSERT (ret == 0, "init of a valid configuration failed: %d", ret);
  ret = iio_gts_all_avail_scales (&gts, &vals, &type, &len);
  HEGEL_ASSERT (ret == IIO_AVAIL_LIST, "all_avail_scales returned %d", ret);
  for (int i = 0; i < len / 2; i++)
    for (int j = i + 1; j < len / 2; j++)
      HEGEL_ASSERT (!(vals[2 * i] == vals[2 * j] && vals[2 * i + 1] == vals[2 * j + 1]),
                    "scale %d.%09d listed twice (entries %d and %d)",
                    vals[2 * i], vals[2 * i + 1], i, j);
  iio_gts_purge_avail_tables (&gts);
}

int main (void)
{
  hegel_run_test_n (test_unique, 1000);
  return 0;
}
