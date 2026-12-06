/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* drivers/clk/clk-multiplier.c without CLK_SET_RATE_PARENT: the flow the
** clk core runs for clk_set_rate(rate) — determine_rate, then
** set_rate(new_rate, parent_rate), then recalc_rate.  Properties:
**  - determine_rate leaves best_parent_rate alone and reports
**    rate = parent * m with 1 <= m <= 2^width - 1, or m == 0 only with
**    CLK_MULTIPLIER_ZERO_BYPASS;
**  - recalc_rate after set_rate equals the rate determine_rate reported
**    (clk_round_rate must predict clk_get_rate after clk_set_rate);
**  - set_rate changes no register bit outside the multiplier field.
** Suspect (from reading): with ZERO_BYPASS and rate < parent rate,
** determine_rate picks multiplier 0 and reports rate 0, while the hardware
** (and recalc_rate) treat field value 0 as bypass, i.e. parent * 1.
** Expected red. */
#include "clk-multiplier.c"

static u32 cpu_reg (u32 raw, bool be) { return be ? __builtin_bswap32 (raw) : raw; }

static void test_mult_consistency (hegel_testcase * tc)
{
  struct clk_multiplier m;
  struct clk_rate_request req;
  unsigned width = hegel_draw_int (tc, 1, 16), shift = hegel_draw_int (tc, 0, 32 - width);
  unsigned maxmult = (1u << width) - 1;
  bool bypass = HEGEL_DRAW_BOOL (), closest = HEGEL_DRAW_BOOL (), be = HEGEL_DRAW_BOOL ();
  unsigned long parent = hegel_draw_u64 (tc, 1, 4000000000UL);
  unsigned long rate = HEGEL_DRAW_BOOL () ? hegel_draw_u64 (tc, 0, 2 * parent)
                                          : hegel_draw_u64 (tc, 0, 1ULL << 44);
  u32 regmem = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX), field, before, after;
  unsigned long mult, got;
  char note[160];

  memset (&m, 0, sizeof m);
  m.reg = &regmem;
  m.width = width;
  m.shift = shift;
  m.flags = (bypass ? CLK_MULTIPLIER_ZERO_BYPASS : 0) | (closest ? CLK_MULTIPLIER_ROUND_CLOSEST : 0)
            | (be ? CLK_MULTIPLIER_BIG_ENDIAN : 0);
  m.hw.kc_num_parents = 1;
  snprintf (note, sizeof note, "width %u shift %u bypass %d closest %d parent %lu rate %lu",
            width, shift, bypass, closest, parent, rate);
  hegel_note (tc, note);

  memset (&req, 0, sizeof req);
  req.rate = rate;
  req.best_parent_rate = parent;
  HEGEL_ASSERT (clk_multiplier_ops.determine_rate (&m.hw, &req) == 0, "determine_rate failed");
  HEGEL_ASSERT (req.best_parent_rate == parent, "best_parent_rate changed to %lu",
                req.best_parent_rate);
  HEGEL_ASSERT (req.rate % parent == 0, "rate %lu not a multiple of parent %lu", req.rate, parent);
  mult = req.rate / parent;
  HEGEL_ASSERT (mult <= maxmult && (mult >= 1 || bypass), "multiplier %lu (max %u, bypass %d)",
                mult, maxmult, bypass);

  field = (u32) GENMASK (width + shift - 1, shift);
  before = cpu_reg (regmem, be);
  HEGEL_ASSERT (clk_multiplier_ops.set_rate (&m.hw, req.rate, parent) == 0, "set_rate failed");
  after = cpu_reg (regmem, be);
  HEGEL_ASSERT ((after & ~field) == (before & ~field), "set_rate changed bits outside the field:"
                " %#x -> %#x", before, after);
  got = clk_multiplier_ops.recalc_rate (&m.hw, parent);
  HEGEL_ASSERT (got == req.rate, "determine_rate predicted %lu, the clock runs at %lu "
                "(field %lu)", req.rate, got, mult);
}

int main (void)
{
  hegel_run_test_n (test_mult_consistency, 1000);
  return 0;
}
