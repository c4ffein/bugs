/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* drivers/clk/clk-gate.c against a one-bit model.  A gate registered
** through clk_hw_register_gate with drawn bit_idx, SET_TO_DISABLE,
** HIWORD_MASK and BIG_ENDIAN, then a drawn sequence of enable / disable,
** with other users of the shared register flipping other bits in between.
** Properties after every operation:
**  - is_enabled() is 1 after enable and 0 after disable;
**  - the gate bit holds (enabled XOR SET_TO_DISABLE);
**  - without HIWORD_MASK no other bit changes; with it the write is exactly
**    BIT(bit_idx + 16) | (bit value << bit_idx);
**  - registration refuses HIWORD_MASK with bit_idx > 15 and accepts the rest.
** Expected green. */
#include "clk-gate.c"

static u32 cpu_reg (u32 raw, bool be) { return be ? __builtin_bswap32 (raw) : raw; }

static void test_gate (hegel_testcase * tc)
{
  bool hiword = HEGEL_DRAW_BOOL (), be = HEGEL_DRAW_BOOL (), inv = HEGEL_DRAW_BOOL ();
  unsigned bit = hegel_draw_int (tc, 0, 31), steps, s;
  u8 flags = (hiword ? CLK_GATE_HIWORD_MASK : 0) | (be ? CLK_GATE_BIG_ENDIAN : 0)
             | (inv ? CLK_GATE_SET_TO_DISABLE : 0);
  u32 regmem = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  spinlock_t lock = { 0 };
  struct clk_hw * hw;
  char note[96];

  snprintf (note, sizeof note, "bit %u hiword %d be %d set_to_disable %d", bit, hiword, be, inv);
  hegel_note (tc, note);
  hw = clk_hw_register_gate (NULL, "gate", "parent", 0, &regmem, (u8) bit, flags,
                             HEGEL_DRAW_BOOL () ? &lock : NULL);
  if (hiword && bit > 15) {
    HEGEL_ASSERT (IS_ERR (hw), "HIWORD gate with bit %u accepted", bit);
    return;
  }
  HEGEL_ASSERT (!IS_ERR (hw) && hw, "valid gate refused");
  HEGEL_ASSERT (hw->kc_num_parents == 1, "gate with a parent registered with %u parents",
                hw->kc_num_parents);

  steps = hegel_draw_int (tc, 1, 10);
  for (s = 0; s < steps; s++) {
    bool en = HEGEL_DRAW_BOOL ();
    u32 before, after, b = 1u << bit;
    unsigned want_bit = (unsigned) (en ^ inv);
    if (!hiword) {
      u32 noise = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX) & ~b;
      regmem = cpu_reg ((cpu_reg (regmem, be) & b) | noise, be);
    }
    before = cpu_reg (regmem, be);
    if (en)
      HEGEL_ASSERT (clk_gate_ops.enable (hw) == 0, "enable failed");
    else
      clk_gate_ops.disable (hw);
    after = cpu_reg (regmem, be);
    HEGEL_ASSERT (((after >> bit) & 1) == want_bit, "%s: gate bit %u is %u, want %u",
                  en ? "enable" : "disable", bit, (after >> bit) & 1, want_bit);
    if (hiword)
      HEGEL_ASSERT (after == ((1u << (bit + 16)) | (want_bit << bit)),
                    "HIWORD write %#x", after);
    else
      HEGEL_ASSERT ((after & ~b) == (before & ~b), "%s changed other bits: %#x -> %#x",
                    en ? "enable" : "disable", before, after);
    HEGEL_ASSERT (clk_gate_ops.is_enabled (hw) == (int) en, "is_enabled %d after %s",
                  clk_gate_ops.is_enabled (hw), en ? "enable" : "disable");
  }
  clk_hw_unregister_gate (hw);
}

int main (void)
{
  hegel_run_test_n (test_gate, 1000);
  return 0;
}
