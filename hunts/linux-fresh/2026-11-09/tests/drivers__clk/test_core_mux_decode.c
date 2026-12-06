/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk_mux_val_to_index (drivers/clk/clk-mux.c, exported) decodes a field
** value read from the register.  Property: it is the inverse of
** clk_mux_index_to_val on that function's image and rejects the rest:
** for any field value v, it returns either -EINVAL or an index i <
** num_parents with clk_mux_index_to_val(i) == v.  A value no parent
** encodes to (a reset value, a glitch, a firmware setting) then makes the
** clk core see the mux as orphaned instead of silently picking a parent.
**
** Suspect (from reading): with CLK_MUX_INDEX_BIT, a value with several
** bits set decodes as its lowest bit, and 0 decodes as parent 0 (1 << 0 is
** 1, not 0); with CLK_MUX_INDEX_ONE, 0 decodes as parent 0 (whose value
** is 1).  Possibly intended as tolerance for reset values, so this is
** filed as low severity; expected red. */
#include "clk-mux.c"

static void test_mux_decode (hegel_testcase * tc)
{
  int mode = hegel_draw_int (tc, 0, 3);
  unsigned n = hegel_draw_int (tc, 1, mode == 2 ? 16 : 32), i;
  u8 flags = mode == 1 ? CLK_MUX_INDEX_ONE : mode == 2 ? CLK_MUX_INDEX_BIT : 0;
  u32 * table = NULL, v;
  struct clk_hw hw;
  int got;
  char note[96];

  memset (&hw, 0, sizeof hw);
  hw.kc_num_parents = n;
  if (mode == 3) {
    table = hegel_alloc (tc, n * sizeof (*table));
    for (i = 0; i < n; i++)
      table[i] = i * 3 + 1;     /* distinct; 0 and multiples of 3 encode nothing */
  }
  v = HEGEL_DRAW_BOOL () ? (u32) hegel_draw_int (tc, 0, 3 * n + 2)
                         : (u32) hegel_draw_u64 (tc, 0, (1ULL << (mode == 2 ? n : 8)) - 1);
  snprintf (note, sizeof note, "mode %d (flags %#x) n %u value %#x", mode, flags, n, v);
  hegel_note (tc, note);

  got = clk_mux_val_to_index (&hw, table, flags, v);
  if (got != -EINVAL) {
    HEGEL_ASSERT (got >= 0 && (unsigned) got < n, "value %#x decoded as %d of %u parents",
                  v, got, n);
    HEGEL_ASSERT (clk_mux_index_to_val (table, flags, (u8) got) == v,
                  "value %#x decoded as parent %d, which encodes as %#x", v, got,
                  clk_mux_index_to_val (table, flags, (u8) got));
  } else {
    for (i = 0; i < n; i++)
      HEGEL_ASSERT (clk_mux_index_to_val (table, flags, (u8) i) != v,
                    "value %#x rejected, but parent %u encodes to it", v, i);
  }
}

int main (void)
{
  hegel_run_test_n (test_mux_decode, 1000);
  return 0;
}
