/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (packing): the early-mode length packers in trx.h lay a packet
** count and five lengths into two 32-bit words without overlap.  Each field
** set to a drawn value reads back (from the raw words, by the field's
** documented mask) as the value truncated to the field width, and setting
** any field leaves the others unchanged.  len2 is split across len2_1
** (word0[31:28]) and len2_2 (word1[7:0]); together they carry a 12-bit
** length, checked as a round-trip through the two setters. */
#include <stdlib.h>
#include "rtl_trx_harness.h"

/* field: setter, word, lo-bit, hi-bit  (from trx.h's GENMASKs) */
#define FIELDS(X) \
  X (pktnum, set_earlymode_pktnum, 0,  0,  3) \
  X (len0,   set_earlymode_len0,   0,  4,  15) \
  X (len1,   set_earlymode_len1,   0,  16, 27) \
  X (len2_1, set_earlymode_len2_1, 0,  28, 31) \
  X (len2_2, set_earlymode_len2_2, 1,  0,  7) \
  X (len3,   set_earlymode_len3,   1,  8,  19) \
  X (len4,   set_earlymode_len4,   1,  20, 31)

enum {
#define E(n, s, w, lo, hi) f_##n,
  FIELDS (E)
#undef E
  NFIELDS
};
static const struct { void (*set) (__le32 *, u32); int word, lo, hi; } flds[] = {
#define E(n, s, w, lo, hi) { s, w, lo, hi },
  FIELDS (E)
#undef E
};

static u32 read_field (__le32 *d, int i)
{
  u32 w = le32_to_cpu (d[flds[i].word]);
  int width = flds[i].hi - flds[i].lo + 1;
  u32 mask = width >= 32 ? 0xFFFFFFFFu : ((1u << width) - 1u);
  return (w >> flds[i].lo) & mask;
}
static u32 width_mask (int i)
{
  int width = flds[i].hi - flds[i].lo + 1;
  return width >= 32 ? 0xFFFFFFFFu : ((1u << width) - 1u);
}

static void test_earlymode (hegel_testcase *tc)
{
  struct { u32 lo[GUARD]; __le32 w[2]; u32 hi[GUARD]; } b;
  u32 vals[NFIELDS];
  int i, g;

  for (g = 0; g < GUARD; g++) {
    b.lo[g] = 0xA5A5A5A5u;
    b.hi[g] = 0x5A5A5A5Au;
  }
  b.w[0] = cpu_to_le32 (0);
  b.w[1] = cpu_to_le32 (0);

  /* set every field to a drawn value */
  for (i = 0; i < NFIELDS; i++) {
    vals[i] = (u32) hegel_draw_i64 (tc, 0, 0xFFFFFFFFLL);
    flds[i].set (b.w, vals[i]);
  }
  for (g = 0; g < GUARD; g++) {
    HEGEL_ASSERT (b.lo[g] == 0xA5A5A5A5u, "early-mode packer wrote below the buffer");
    HEGEL_ASSERT (b.hi[g] == 0x5A5A5A5Au, "early-mode packer wrote past the 8-byte buffer");
  }
  /* each field reads back truncated, i.e. the packers do not overlap */
  for (i = 0; i < NFIELDS; i++)
    HEGEL_ASSERT (read_field (b.w, i) == (vals[i] & width_mask (i)),
      "field %d reads 0x%x, expected 0x%x (a packer overlaps another)",
      i, read_field (b.w, i), vals[i] & width_mask (i));

  /* len2 round-trips as a 12-bit value through its two halves */
  {
    u32 len2 = (u32) hegel_draw_int (tc, 0, 0xFFF);
    b.w[0] = cpu_to_le32 (0);
    b.w[1] = cpu_to_le32 (0);
    set_earlymode_len2_1 (b.w, len2 & 0xF);
    set_earlymode_len2_2 (b.w, len2 >> 4);
    {
      u32 got = read_field (b.w, f_len2_1) | (read_field (b.w, f_len2_2) << 4);
      HEGEL_ASSERT (got == len2, "len2 round-trip: 0x%x -> 0x%x", len2, got);
    }
  }
}

int main (void)
{
  rtl_run (test_earlymode, 1000);
  return 0;
}
