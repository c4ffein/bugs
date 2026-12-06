/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-si514.c: determine_rate contract.  When si514_determine_rate()
** returns 0 the rate it leaves in req->rate is the one the framework will
** pass to set_rate, so it must be a rate the chip can make: either the
** request rate 0 (left 0), or a rate in [SI514_MIN_FREQ, SI514_MAX_FREQ]
** close to the request that si514_set_rate() then accepts.  A request out
** of range must be refused with a negative errno, not turned into a rate.
** Requests are drawn on both sides of the valid range. */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-si514.c"
#include "drv_si514_gen.h"

static void test_si514_determine (hegel_testcase *tc)
{
  unsigned long r;
  char buf[160];

  switch (hegel_draw_int (tc, 0, 2)) {
  case 0: r = drv_si514_draw_freq (tc); break;
  case 1: r = (unsigned long)hegel_draw_u64 (tc, 1, SI514_MIN_FREQ - 1); break;
  default: r = (unsigned long)hegel_draw_u64 (tc, SI514_MAX_FREQ + 1, 4ULL * SI514_MAX_FREQ);
  }

  struct clk_si514 data;
  memset (&data, 0, sizeof data);
  memset (&drv_fake_regmap, 0, sizeof drv_fake_regmap);
  data.regmap = &drv_fake_regmap;

  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = r;
  req.min_rate = 0;
  req.max_rate = ULONG_MAX;
  snprintf (buf, sizeof buf, "request=%lu", r);
  hegel_note (tc, buf);

  int ret = si514_determine_rate (&data.hw, &req);
  snprintf (buf, sizeof buf, "ret=%d req.rate=%lu", ret, req.rate);
  hegel_note (tc, buf);
  if (ret < 0)
    return; /* refused: fine */
  HEGEL_ASSERT (ret == 0, "determine_rate returned %d", ret);
  HEGEL_ASSERT (req.rate >= SI514_MIN_FREQ && req.rate <= SI514_MAX_FREQ,
                "determine_rate(%lu) succeeded with rate %lu, outside the chip's range",
                r, req.rate);
  long long diff = (long long)req.rate - (long long)r;
  HEGEL_ASSERT (diff >= -1 && diff <= 1, "determine_rate(%lu) -> %lu", r, req.rate);
  int err = si514_set_rate (&data.hw, req.rate, 0);
  HEGEL_ASSERT (err == 0, "set_rate(%lu) after determine_rate accepted it: %d", req.rate, err);
}

int main (void)
{
  hegel_run_test_n (test_si514_determine, 1000);
  return 0;
}
