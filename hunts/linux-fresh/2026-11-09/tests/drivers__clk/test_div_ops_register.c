/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk_divider_ops on a fake 32-bit register: .determine_rate, .set_rate,
** .recalc_rate with a random field position, little or big endian, with or
** without CLK_DIVIDER_HIWORD_MASK.  Properties:
**   - set_rate leaves every bit outside the field unchanged (HIWORD: the
**     written word is exactly write-mask << 16 | value, field in the low half);
**   - the field holds a value within the mask;
**   - recalc_rate after set_rate returns the rate determine_rate promised.
** (A set_rate that returns an error is test_div_determine_set's business;
** here it ends the case.) */
#include "div_harness.h"

static u32 reg;

static void test_ops_register (hegel_testcase *tc)
{
  struct div_cfg c;
  struct clk_divider d;
  char buf[256];

  div_reset (tc);
  div_gen_cfg (tc, &c, DM_ALL_BUT_EVEN, 16);
  bool hiword = hegel_draw_bool (tc);
  bool be = hegel_draw_bool (tc);
  int shift = hegel_draw_int (tc, 0, (hiword ? 16 : 32) - c.width);
  u32 init = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFull);
  unsigned long p = div_draw_parent (tc);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 1, p);
  if (hiword)
    c.flags |= CLK_DIVIDER_HIWORD_MASK;
  if (be)
    c.flags |= CLK_DIVIDER_BIG_ENDIAN;
  div_note_cfg (tc, &c);
  snprintf (buf, sizeof buf, "shift=%d reg=0x%08x parent=%lu rate=%lu", shift, init, p, rate);
  hegel_note (tc, buf);

  memset (&d, 0, sizeof d);
  d.reg = &reg;
  d.shift = (u8) shift;
  d.width = c.width;
  d.flags = (u16) c.flags;
  d.table = c.table;
  reg = be ? __builtin_bswap32 (init) : init;

  struct clk_rate_request req = { 0 };
  req.rate = rate;
  req.best_parent_rate = p;
  int ret = clk_divider_ops.determine_rate (&d.hw, &req);
  HEGEL_ASSERT (ret == 0, "determine_rate returned %d", ret);
  ret = clk_divider_ops.set_rate (&d.hw, req.rate, p);
  if (ret != 0)
    return;

  u32 after = be ? __builtin_bswap32 (reg) : reg;
  u32 fmask = (u32) (div_fmask (c.width) << shift);
  u32 field = (after & fmask) >> shift;
  snprintf (buf, sizeof buf, "determined=%lu reg after=0x%08x field=%u", req.rate, after, field);
  hegel_note (tc, buf);
  if (hiword) {
    u32 expect_hi = (u32) div_fmask (c.width) << (shift + 16);
    HEGEL_ASSERT ((after & 0xFFFF0000u) == expect_hi, "HIWORD: write-mask half 0x%08x, want 0x%08x",
                  after & 0xFFFF0000u, expect_hi);
    HEGEL_ASSERT ((after & 0xFFFFu & ~fmask) == 0, "HIWORD: stray low bits 0x%08x", after);
  } else {
    HEGEL_ASSERT ((after & ~fmask) == (init & ~fmask),
                  "set_rate changed bits outside the field: 0x%08x -> 0x%08x (field 0x%08x)", init,
                  after, fmask);
  }
  unsigned long r2 = clk_divider_ops.recalc_rate (&d.hw, p);
  HEGEL_ASSERT (div_warn_count == 0, "recalc WARNed after set_rate");
  HEGEL_ASSERT (r2 == req.rate, "recalc after set_rate %lu != determined %lu", r2, req.rate);
}

int main (void)
{
  hegel_run_test_n (test_ops_register, 2000);
  return 0;
}
