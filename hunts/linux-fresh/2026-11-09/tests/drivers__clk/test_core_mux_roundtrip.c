/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* drivers/clk/clk-mux.c: a basic mux registered through
** __clk_hw_register_mux with a drawn valid configuration (plain index,
** CLK_MUX_INDEX_ONE, CLK_MUX_INDEX_BIT or a table of distinct values; field
** at a drawn shift wide enough for every parent's value; HIWORD_MASK and
** BIG_ENDIAN drawn), then a drawn sequence of set_parent calls, with other
** users of the shared register flipping bits outside the field in between.
** Properties after every set_parent(i):
**  - get_parent() == i  (and clk_mux_val_to_index(clk_mux_index_to_val(i)) == i);
**  - without HIWORD_MASK, every register bit outside the field keeps its
**    value; with it, the write is exactly mask << (shift + 16) | val << shift;
**  - registration accepts the configuration (it is valid), and refuses a
**    HIWORD_MASK field that does not fit the low 16 bits.
** Expected green. */
#include "clk-mux.c"

enum { MODE_PLAIN, MODE_ONE, MODE_BIT, MODE_TABLE };

static u32 cpu_reg (u32 raw, bool be) { return be ? __builtin_bswap32 (raw) : raw; }

static void test_mux_roundtrip (hegel_testcase * tc)
{
  int mode = hegel_draw_int (tc, MODE_PLAIN, MODE_TABLE);
  bool hiword = HEGEL_DRAW_BOOL (), be = HEGEL_DRAW_BOOL ();
  unsigned n, width, need, shift, maxw, i, steps, s;
  u32 * table = NULL, mask, regmem;
  u8 flags = 0;
  struct clk_hw * hw;
  struct clk_mux * mux;
  spinlock_t lock = { 0 };
  char note[160];

  n = hegel_draw_int (tc, 1, mode == MODE_BIT ? 16 : 64);
  switch (mode) {
  case MODE_PLAIN: need = n > 1 ? (unsigned) fls (n - 1) : 1; break;
  case MODE_ONE:   need = (unsigned) fls (n); flags |= CLK_MUX_INDEX_ONE; break;
  case MODE_BIT:   need = n; flags |= CLK_MUX_INDEX_BIT; break;
  default:         need = hegel_draw_int (tc, n > 1 ? fls (n - 1) : 1, 8); break;
  }
  maxw = hiword ? 16 : 32;
  hegel_assume (tc, need <= maxw);
  width = hegel_draw_int (tc, need, need + 2 > maxw ? maxw : need + 2);
  shift = hegel_draw_int (tc, 0, maxw - width);
  mask = width >= 32 ? 0xffffffffu : (1u << width) - 1;
  if (mode == MODE_TABLE) {
    /* n distinct values in 0..mask: ascending with drawn gaps, then a
    ** drawn shuffle (tables need not be sorted). */
    u64 slack = (u64) mask + 1 - n, v = 0;
    table = hegel_alloc (tc, n * sizeof (*table));
    for (i = 0; i < n; i++) {
      u64 gap = hegel_draw_u64 (tc, 0, slack > 1000 ? 1000 : slack);
      slack -= gap;
      v += gap;
      table[i] = (u32) v;
      v++;
    }
    for (i = n - 1; i > 0; i--) {
      unsigned j = hegel_draw_int (tc, 0, i);
      u32 t = table[i];
      table[i] = table[j];
      table[j] = t;
    }
  }
  if (hiword)
    flags |= CLK_MUX_HIWORD_MASK;
  if (be)
    flags |= CLK_MUX_BIG_ENDIAN;
  regmem = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  snprintf (note, sizeof note, "mode %d n %u width %u shift %u hiword %d be %d", mode, n, width,
            shift, hiword, be);
  hegel_note (tc, note);

  hw = __clk_hw_register_mux (NULL, NULL, "mux", (u8) n, NULL, NULL, NULL, 0, &regmem,
                              (u8) shift, mask, flags, table, HEGEL_DRAW_BOOL () ? &lock : NULL);
  HEGEL_ASSERT (!IS_ERR (hw) && hw != NULL, "valid mux refused (%ld)", PTR_ERR (hw));
  mux = to_clk_mux (hw);
  HEGEL_ASSERT (hw->kc_num_parents == n, "registered with %u parents", hw->kc_num_parents);

  steps = hegel_draw_int (tc, 1, 8);
  for (s = 0; s < steps; s++) {
    unsigned idx = hegel_draw_int (tc, 0, n - 1);
    u32 field = mask << shift, before, after, val;
    int got;

    if (!hiword) {
      /* Another user of the register changes bits outside our field. */
      u32 noise = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX) & ~field;
      regmem = cpu_reg ((cpu_reg (regmem, be) & field) | noise, be);
    }
    before = cpu_reg (regmem, be);
    HEGEL_ASSERT (clk_mux_ops.set_parent (hw, (u8) idx) == 0, "set_parent failed");
    after = cpu_reg (regmem, be);
    val = clk_mux_index_to_val (table, flags, (u8) idx);
    HEGEL_ASSERT (val <= mask, "index %u encodes as %u, beyond mask %#x", idx, val, mask);
    if (hiword)
      HEGEL_ASSERT (after == ((mask << (shift + 16)) | (val << shift)),
                    "HIWORD write %#x, want %#x", after, (mask << (shift + 16)) | (val << shift));
    else
      HEGEL_ASSERT ((after & ~field) == (before & ~field),
                    "set_parent(%u) changed bits outside the field: %#x -> %#x", idx, before,
                    after);
    got = clk_mux_ops.get_parent (hw);
    HEGEL_ASSERT (got == (int) idx, "set_parent(%u) then get_parent() = %d (reg %#x)", idx, got,
                  after);
    HEGEL_ASSERT (clk_mux_val_to_index (hw, table, flags, val) == (int) idx,
                  "val_to_index(index_to_val(%u)) = %d", idx,
                  clk_mux_val_to_index (hw, table, flags, val));
  }
  clk_hw_unregister_mux (hw);

  /* A HIWORD field must fit the low 16 bits. */
  {
    unsigned w = hegel_draw_int (tc, 1, 16), sh = hegel_draw_int (tc, 0, 31);
    u32 m = (1u << w) - 1;
    struct clk_hw * h2;
    hegel_assume (tc, sh + w <= 32);
    h2 = __clk_hw_register_mux (NULL, NULL, "mux2", 2, NULL, NULL, NULL, 0, &regmem, (u8) sh, m,
                                CLK_MUX_HIWORD_MASK, NULL, NULL);
    HEGEL_ASSERT (IS_ERR (h2) == (w + sh > 16), "HIWORD mux width %u shift %u: %s", w, sh,
                  IS_ERR (h2) ? "refused" : "accepted");
    if (!IS_ERR (h2))
      clk_hw_unregister_mux (h2);
  }
}

int main (void)
{
  hegel_run_test_n (test_mux_roundtrip, 1000);
  return 0;
}
