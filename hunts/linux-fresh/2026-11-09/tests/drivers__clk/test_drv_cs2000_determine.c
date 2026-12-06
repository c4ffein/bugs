/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-cs2000-cp.c, dynamic mode: cs2000_determine_rate(r2) after an
** earlier set_rate(r1).  determine_rate rounds through
** cs2000_rate_to_ratio / cs2000_ratio_to_rate using priv->lf_ratio, which
** is whatever the LAST set_rate chose for r1, while the set_rate that
** follows determine_rate will choose a format for r2.  The rate it returns
** is what the framework then programs, so it must be the request rounded
** down by at most one 20.12 step: det <= r2 and r2 - det <= parent/4096 + 1.
** And programming det must reproduce det (set_rate + recalc). */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-cs2000-cp.c"
#include "drv_cs2000_gen.h"

static void test_cs2000_determine (hegel_testcase *tc)
{
  unsigned long parent, r1, r2;
  struct cs2000_priv priv;
  struct i2c_client client;
  char buf[220];

  drv_cs2000_draw (tc, &parent, &r1);
  r2 = drv_cs2000_draw_rate (tc, parent);
  drv_cs2000_init (&priv, &client);

  HEGEL_ASSERT (__cs2000_set_rate (&priv, 0, r1, parent) == 0, "set_rate(r1) failed");
  bool lf_before = priv.lf_ratio;

  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = r2;
  req.best_parent_rate = parent;
  req.max_rate = ULONG_MAX;
  int ret = cs2000_determine_rate (&priv.hw, &req);
  snprintf (buf, sizeof buf, "parent=%lu r1=%lu (lf=%d) r2=%lu -> ret=%d det=%lu",
            parent, r1, (int)lf_before, r2, ret, req.rate);
  hegel_note (tc, buf);
  HEGEL_ASSERT (ret == 0, "determine_rate = %d", ret);
  unsigned long det = req.rate;
  HEGEL_ASSERT (det <= r2 && r2 - det <= parent / 4096 + 1,
                "determine_rate(%lu, parent %lu) after set_rate(%lu) returned %lu",
                r2, parent, r1, det);

  HEGEL_ASSERT (__cs2000_set_rate (&priv, 0, det, parent) == 0, "set_rate(det) failed");
  unsigned long back = cs2000_recalc_rate (&priv.hw, parent);
  HEGEL_ASSERT (back <= det && det - back <= parent / 4096 + 1,
                "programming the determined rate %lu gives %lu", det, back);
}

int main (void)
{
  hegel_run_test_n (test_cs2000_determine, 1500);
  return 0;
}
