/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* acp5x_i2s_set_tdm_slot (acp5x-i2s.c): the TDM frame format word.
**
** The word is FRM_LEN | (slots << 15) | (slot_len << 18): a 3-bit slot
** count at bits 15-17 and the slot length from bit 18.  The generic ACP
** driver (sound/soc/amd/acp/acp-i2s.c) programs the same layout on the
** Renoir / Rembrandt ACPs and encodes it as: 1..7 slots as is, 8 slots as
** 0, anything else -EINVAL.  Differential against that rule, for any
** slots, slot width and masks:
**   - it returns 0 exactly for slot width 8/16/24/32 and slots 1..8;
**   - then FRM_LEN is bits 0-14, bits 15-17 hold slots (0 for 8), and the
**     field from bit 18 holds the slot length (8/16/24, 0 for 32) -- no
**     bit of the slot count spills into it;
**   - on -EINVAL tdm_fmt is left as it was. */
#include "acp5x-i2s.c"
#include "vg_fake.h"

static void test_tdm_slot (hegel_testcase *tc)
{
  static const int widths[] = { 8, 16, 24, 32, 0, 12, 20, 64 };
  struct i2s_dev_data adata;
  struct snd_soc_dai dai;
  int slots = hegel_draw_int (tc, 0, 3) == 0 ? hegel_draw_int (tc, INT_MIN, INT_MAX)
                                              : hegel_draw_int (tc, -1, 16);
  int width = widths[hegel_draw_int (tc, 0, 7)];
  u32 tx = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu), rx = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  int valid = (width == 8 || width == 16 || width == 24 || width == 32) && slots >= 1 && slots <= 8;
  int rc;
  char note[96];

  memset (&adata, 0, sizeof adata);
  adata.tdm_fmt = 0xDEADBEEF;
  dai.drvdata = &adata;
  snprintf (note, sizeof note, "slots %d width %d", slots, width);
  hegel_note (tc, note);

  rc = acp5x_i2s_set_tdm_slot (&dai, tx, rx, slots, width);

  if (!valid) {
    HEGEL_ASSERT (rc == -EINVAL, "slots %d width %d accepted (rc %d, fmt 0x%08x)", slots, width,
                  rc, adata.tdm_fmt);
    HEGEL_ASSERT (adata.tdm_fmt == 0xDEADBEEF, "rejected call changed tdm_fmt");
    return;
  }
  HEGEL_ASSERT (rc == 0, "slots %d width %d rejected (%d)", slots, width, rc);
  {
    u32 f = adata.tdm_fmt;
    u32 want_slots = slots == 8 ? 0 : (u32) slots;
    u32 want_len = width == 32 ? 0 : (u32) width;
    HEGEL_ASSERT ((f & 0x7FFF) == FRM_LEN, "frame length field 0x%x", f & 0x7FFF);
    HEGEL_ASSERT (((f >> 15) & 7) == want_slots, "slot field %u for %d slots (word 0x%08x)",
                  (f >> 15) & 7, slots, f);
    HEGEL_ASSERT ((f >> 18) == want_len, "slot length field %u for width %d (word 0x%08x): the "
                  "slot count spilled into it", f >> 18, width, f);
  }
}

int main (void)
{
  hegel_run_test_n (test_tdm_slot, 1000);
  return 0;
}
