/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* divider_recalc_rate / divider_get_val round trip.
** For a valid register value v: recalc(v) == ceil(parent / div(v)) (model),
** no WARN, and divider_get_val(recalc(v), parent) is accepted and maps back
** to a value with the same rate (clk_set_rate(clk, clk_get_rate(clk)) must be
** a no-op, never -EINVAL). */
#include "div_harness.h"

static void test_recalc_getval (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_hw hw = { 0 };
  char buf[256];

  div_reset (tc);
  div_gen_cfg (tc, &c, DM_ALL_BUT_EVEN, 16);
  unsigned long p = div_draw_parent (tc);
  unsigned int v = div_draw_valid_val (tc, &c);
  div_note_cfg (tc, &c);
  snprintf (buf, sizeof buf, "parent=%lu val=%u", p, v);
  hegel_note (tc, buf);

  u64 d = div_model_div (&c, v);
  unsigned long r = divider_recalc_rate (&hw, p, v, c.table, c.flags, c.width);
  HEGEL_ASSERT (div_warn_count == 0, "recalc WARNed on valid val %u", v);
  HEGEL_ASSERT (r == div_ceil (p, d), "recalc(%u) = %lu, model ceil(%lu/%llu) = %llu", v, r, p,
                (unsigned long long) d, (unsigned long long) div_ceil (p, d));

  int v2 = divider_get_val (r, p, c.table, c.width, c.flags);
  HEGEL_ASSERT (v2 >= 0, "divider_get_val(%lu, %lu) = %d for a rate recalc produced (val %u)",
                r, p, v2, v);
  unsigned long r2 = divider_recalc_rate (&hw, p, (unsigned int) v2, c.table, c.flags, c.width);
  HEGEL_ASSERT (div_warn_count == 0, "recalc WARNed on the value get_val returned (%d)", v2);
  HEGEL_ASSERT (r2 == r, "get_val(recalc(%u)=%lu) = %d whose rate is %lu", v, r, v2, r2);
}

int main (void)
{
  hegel_run_test_n (test_recalc_getval, 2000);
  return 0;
}
