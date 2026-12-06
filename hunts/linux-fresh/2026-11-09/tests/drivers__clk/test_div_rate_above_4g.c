/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Rates above 2^32 Hz (~4.29 GHz) on 64-bit: parent in [2^32, 2^38],
** request in [2^32, parent].  clk-divider.c divides by a RATE with
** DIV_ROUND_UP_ULL(parent, rate) (_div_round_up, _div_round_closest,
** divider_get_val), and DIV_ROUND_UP_ULL goes through do_div, whose divisor
** is 32-bit: a rate >= 2^32 is truncated (and 2^32 itself becomes 0).
** Properties (no ROUND_CLOSEST, no CLK_SET_RATE_PARENT):
**   - determine_rate returns the highest achievable rate <= request (model);
**   - divider_get_val(recalc(v), parent) maps back to a value with the same
**     rate, for a register value v whose rate is above 2^32. */
#include "div_harness.h"

static void test_rate_above_4g (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_hw hw = { 0 };
  char buf[256];

  div_reset (tc);
  div_gen_cfg (tc, &c, DM_ALL_BUT_EVEN, 16);
  unsigned long p = (unsigned long) hegel_draw_u64 (tc, 1ull << 32, 1ull << 38);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 1ull << 32, p);
  div_note_cfg (tc, &c);
  snprintf (buf, sizeof buf, "parent=%lu rate=%lu", p, rate);
  hegel_note (tc, buf);

  u64 best_below = 0, lowest = UINT64_MAX;
  for (unsigned int i = 0; i < div_nvals (&c); i++) {
    u64 d = div_model_div (&c, div_val_at (&c, i));
    if (!d)
      continue;
    u64 r = div_ceil (p, d);
    if (r <= rate && r > best_below)
      best_below = r;
    if (r < lowest)
      lowest = r;
  }
  u64 expect = best_below ? best_below : lowest;

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = p;
  divider_determine_rate (&hw, &req, c.table, c.width, c.flags);
  HEGEL_ASSERT (req.rate == expect, "determined %lu, model %llu", req.rate,
                (unsigned long long) expect);

  /* round trip from the register side, for a value giving > 2^32 Hz */
  unsigned int nv = div_nvals (&c), nk = 0;
  unsigned int *cand = hegel_alloc (tc, (size_t) nv * sizeof *cand);
  for (unsigned int i = 0; i < nv; i++) {
    u64 dd = div_model_div (&c, div_val_at (&c, i));
    if (dd && div_ceil (p, dd) > 0xFFFFFFFFull)
      cand[nk++] = div_val_at (&c, i);
  }
  if (nk == 0)
    return;
  unsigned int v = cand[hegel_draw_int (tc, 0, (int) nk - 1)];
  u64 d = div_model_div (&c, v);
  unsigned long r = divider_recalc_rate (&hw, p, v, c.table, c.flags, c.width);
  snprintf (buf, sizeof buf, "val=%u div=%llu recalc=%lu", v, (unsigned long long) d, r);
  hegel_note (tc, buf);
  int v2 = divider_get_val (r, p, c.table, c.width, c.flags);
  HEGEL_ASSERT (v2 >= 0, "get_val rejects recalc's own rate %lu (ret %d)", r, v2);
  unsigned long r2 = divider_recalc_rate (&hw, p, (unsigned int) v2, c.table, c.flags, c.width);
  HEGEL_ASSERT (r2 == r, "get_val(%lu) = %d whose rate is %lu", r, v2, r2);
}

int main (void)
{
  hegel_run_test_n (test_rate_above_4g, 1000);
  return 0;
}
