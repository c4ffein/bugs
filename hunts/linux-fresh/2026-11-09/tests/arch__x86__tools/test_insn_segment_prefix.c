/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (metamorphic, insn_decode): a segment-override prefix (26 2e 36
** 3e 64 65) in front of an instruction changes nothing but the length.
** For 14 drawn bytes B (biased toward prefixes/escapes/VEX leaders) and a
** segment prefix S, decoding S:B with 15 bytes and B with 14 bytes (same
** bytes after S) must
**   - return the same value;
**   - on success: length(S:B) == length(B) + 1, prefixes.nbytes + 1, and
**     every field other than prefixes/length identical (REX, VEX, opcode,
**     ModRM, SIB, displacement, immediates, attr, operand/address size).
** Excluded: B starting with 0f 0b (the emulate-prefix probe only looks at
** offset 0), and B whose leading legacy prefixes plus S hold more than 4
** distinct bytes (the decoder stores 4; see test_insn_many_prefixes.c).
** Expected: green. */
#include "hegel_c.h"

#define main insn_sanity_main
#include <insn_sanity.c>
#undef main

#include "insn_util.h"

static int distinct_legacy_prefixes_with (const unsigned char *b, int n, unsigned char extra)
{
  unsigned char seen[16];
  int nseen = 0, i, j, dup;

  seen[nseen++] = extra;
  for (i = 0; i < n && inat_is_legacy_prefix (inat_get_opcode_attribute (b[i])); i++) {
    dup = 0;
    for (j = 0; j < nseen; j++)
      if (seen[j] == b[i])
        dup = 1;
    if (!dup)
      seen[nseen++] = b[i];
  }
  return nseen;
}

static void test_segment_prefix (hegel_testcase *tc)
{
  static const unsigned char segs[6] = { 0x26, 0x2e, 0x36, 0x3e, 0x64, 0x65 };
  unsigned char b[14], sb[15];
  char note[128];
  struct insn plain, pref;
  int mode64 = HEGEL_DRAW_BOOL ();
  enum insn_mode mode = mode64 ? INSN_MODE_64 : INSN_MODE_32;
  unsigned char s = segs[hegel_draw_int (tc, 0, 5)];
  int r1, r2;
  const char *diff;

  insn_draw_buf (tc, b, 14);
  hegel_assume (tc, !(b[0] == 0x0f && b[1] == 0x0b));
  hegel_assume (tc, distinct_legacy_prefixes_with (b, 14, s) <= 4);
  sb[0] = s;
  memcpy (sb + 1, b, 14);

  insn_hex (sb, 15, note, sizeof note);
  hegel_note (tc, mode64 ? "mode 64" : "mode 32");
  hegel_note (tc, note);

  r1 = insn_decode (&plain, b, 14, mode);
  r2 = insn_decode (&pref, sb, 15, mode);
  HEGEL_ASSERT (r1 == r2, "decode(B) = %d (length %d) but decode(%02x:B) = %d (length %d)",
                r1, plain.length, s, r2, pref.length);
  if (r1 != 0)
    return;
  HEGEL_ASSERT (pref.length == plain.length + 1, "length %d with %02x, %d without",
                pref.length, s, plain.length);
  HEGEL_ASSERT (pref.prefixes.nbytes == plain.prefixes.nbytes + 1,
                "prefix bytes %d with %02x, %d without", pref.prefixes.nbytes, s,
                plain.prefixes.nbytes);
  diff = insn_diff (&plain, &pref, 0);
  HEGEL_ASSERT (diff == NULL, "a %02x prefix changed %s", s, diff ? diff : "");
}

int main (void)
{
  hegel_run_test_n (test_segment_prefix, 2000);
  return 0;
}
