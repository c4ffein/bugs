/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si570.c: determine_rate / set_rate agreement.  When
** si570_determine_rate() returns 0 with a non-zero req->rate, the clock
** framework goes on to call set_rate with that rate, so si570_set_rate()
** must accept it.  set_rate refuses rates outside
** [SI570_MIN_FREQ, info->max_freq]; determine_rate only asks whether
** si570_calc_divs finds dividers.  Requests drawn from 1 Hz to 2 GHz, for
** both the Si570 (max 1417.5 MHz) and Si598 (max 525 MHz) descriptors. */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si570.c"
#include "drv_si570_gen.h"

static void test_si570_determine (hegel_testcase *tc)
{
  bool si598 = hegel_draw_bool (tc);
  const struct clk_si570_info *info = si598 ? &clk_si590_info : &clk_si570_info;
  u64 fxtal = drv_si570_draw_fxtal (tc);
  unsigned long f0 = drv_si570_draw_freq (tc, SI570_MIN_FREQ, info->max_freq);
  hegel_assume (tc, drv_si570_divisible (f0));
  unsigned long r;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0: r = drv_si570_draw_freq (tc, SI570_MIN_FREQ, info->max_freq); break;
  case 1: r = (unsigned long)hegel_draw_u64 (tc, 1, SI570_MIN_FREQ - 1); break;
  default: r = (unsigned long)hegel_draw_u64 (tc, info->max_freq + 1, 2000000000ULL); break;
  }

  struct clk_si570 data;
  struct i2c_client client;
  char buf[200];

  drv_si570_init (&data, &client, info, fxtal);
  HEGEL_ASSERT (si570_set_frequency (&data, f0) == 0, "set_frequency(%lu) failed", f0);
  data.frequency = f0;

  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = r;
  req.max_rate = ULONG_MAX;
  int ret = si570_determine_rate (&data.hw, &req);
  snprintf (buf, sizeof buf, "%s f0=%lu request=%lu -> ret=%d rate=%lu",
            si598 ? "si598" : "si570", f0, r, ret, req.rate);
  hegel_note (tc, buf);
  if (ret < 0 || req.rate == 0)
    return; /* refused */
  int err = si570_set_rate (&data.hw, req.rate, 0);
  HEGEL_ASSERT (err == 0, "determine_rate accepted %lu but set_rate refuses it (%d)",
                req.rate, err);
}

int main (void)
{
  hegel_run_test_n (test_si570_determine, 1000);
  return 0;
}
