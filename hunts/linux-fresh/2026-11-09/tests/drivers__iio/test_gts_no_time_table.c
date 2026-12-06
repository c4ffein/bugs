/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property: devm_iio_init_iio_gts() with a gain table and NO integration
** time table (num_times == 0) either rejects the configuration or builds
** usable tables -- without touching memory outside them.
**
** The helper explicitly supports this shape: iio_gts_sanity_check() only
** rejects "no gains AND no times", and iio_gts_get_total_gain() has a
** "!gts->num_itime" branch returning the bare HW gain.
**
** Suspect: do_combined_scaletable() starts from t_idx = num_itime - 1 = -1
** and memcpy()s scales[-1] (num_hwgain * 2 ints) out of a zero-length
** per-time table array -- an out-of-bounds read (and a NULL/garbage source
** pointer in the kernel, where kzalloc(0) is ZERO_SIZE_PTR).  ASan reports
** it here as a heap-buffer-overflow. */
#include <stdlib.h>
#include "gts_gen.h"

static void test_no_times (hegel_testcase * tc)
{
  struct gts_cfg * c = hegel_alloc (tc, sizeof *c);
  struct iio_gts gts;
  int ret;

  gts_gen_cfg (tc, c, 1, GTS_MAXG, 0, 0);
  gts_note_cfg (tc, c);
  ret = gts_init (c, &gts);
  HEGEL_ASSERT (ret == 0 || ret == -EINVAL, "init returned %d", ret);
  if (ret == 0) {
    /* with no times, the total gain is the HW gain */
    for (int i = 0; i < c->ng; i++) {
      int tg = iio_gts_get_total_gain (&gts, c->g[i].gain, 12345);
      HEGEL_ASSERT (tg == c->g[i].gain, "total gain of %d without times: %d", c->g[i].gain, tg);
    }
    iio_gts_purge_avail_tables (&gts);
  }
}

int main (void)
{
  hegel_run_test_n (test_no_times, 300);
  return 0;
}
