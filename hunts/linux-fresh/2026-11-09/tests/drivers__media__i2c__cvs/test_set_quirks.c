/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (model, cvs_set_quirks): the VID/PID -> quirks lookup.  For an
** arbitrary (vid, pid): if exactly one table entry matches, ctx->quirks is
** that entry's flags; otherwise ctx->quirks is 0.  Checked against an
** independent scan of the same table, and the result is always exactly 0 or
** a known entry's flags (a partial / stale value would be a bug).  Known
** pairs are drawn often so the match paths are exercised. */
#include <stdlib.h>
#include "cvs_harness.h"

/* independent copy of the identifying keys + expected flags (data, not the
** lookup code) */
static const struct { u16 vid, pid; unsigned long q; } known[] = {
  { 0x2ac1, 0x20d0, ICVS_NO_MIPI_CONFIG | ICVS_NO_CAPS | ICVS_NO_FW_UPDATE },
  { 0x2ac1, 0x20d1, ICVS_NO_MIPI_CONFIG | ICVS_NO_CAPS | ICVS_NO_FW_UPDATE },
  { 0x06CB, 0x0701, ICVS_SKIP_FW_RESET | ICVS_HOST_SENSOR_PWR_CTRL | ICVS_HOST_PRIV_CTRL |
                    ICVS_FW_BUF_SIZE_256 | ICVS_FW_HEADER_SIZE_256 },
};
#define NKNOWN (int) (sizeof known / sizeof *known)

static void test_quirks (hegel_testcase *tc)
{
  cvs_env e;
  u16 vid, pid;
  int pick = hegel_draw_int (tc, 0, 2);   /* bias toward known pairs and near-misses */
  unsigned long expect = 0;
  int i, matches = 0;

  cvs_env_init (&e);
  if (pick == 0) {                         /* an exact known pair */
    int k = hegel_draw_int (tc, 0, NKNOWN - 1);
    vid = known[k].vid;
    pid = known[k].pid;
  } else if (pick == 1) {                  /* a known vid, drawn pid (near miss) */
    int k = hegel_draw_int (tc, 0, NKNOWN - 1);
    vid = known[k].vid;
    pid = (u16) hegel_draw_int (tc, 0, 0xFFFF);
  } else {                                 /* fully arbitrary */
    vid = (u16) hegel_draw_int (tc, 0, 0xFFFF);
    pid = (u16) hegel_draw_int (tc, 0, 0xFFFF);
  }

  for (i = 0; i < NKNOWN; i++)
    if (known[i].vid == vid && known[i].pid == pid) {
      expect = known[i].q;
      matches++;
    }

  e.ctx.quirks = 0xdeadbeef;               /* must be overwritten unconditionally */
  cvs_set_quirks (&e.ctx, vid, pid);

  HEGEL_ASSERT (e.ctx.quirks == expect,
                "quirks for (0x%04x,0x%04x) = 0x%lx, expected 0x%lx", vid, pid, e.ctx.quirks,
                expect);
  if (matches == 0)
    HEGEL_ASSERT (e.ctx.quirks == 0, "no table match but quirks = 0x%lx", e.ctx.quirks);
}

int main (void)
{
  cvs_run (test_quirks, 1000);
  return 0;
}
