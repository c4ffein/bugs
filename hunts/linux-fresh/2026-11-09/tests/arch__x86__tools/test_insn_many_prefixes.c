/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract, insn_decode): k distinct legacy prefixes taken from
** the segment overrides and 66 / 67 (k in 0..8, any order), followed by
** NOP (90), form one instruction of k + 1 bytes (<= 9 < 15, so the CPU
** accepts it: redundant prefixes are allowed, the 15-byte limit is the
** only bound).  insn_decode must either report an error or return that
** instruction with length k + 1, opcode 90 and k prefix bytes; what it
** must not do is succeed with a length that ends inside the prefixes.
**
** Reading insn_get_prefixes (tools/arch/x86/lib/insn.c): the loop stores
** at most 4 distinct prefixes and, on a 5th, does "if (nb == 4) /. Invalid
** instruction ./ break;" -- but nothing turns that into an error: the 5th
** prefix byte is then taken as the opcode (attribute: a prefix, no ModRM,
** no immediate) and insn_decode returns 0 with length 5.
** Expected: red for k >= 5 (shrinks to 5 prefixes + 90, length 5 instead
** of 6, decode returning 0). */
#include "hegel_c.h"

#define main insn_sanity_main
#include <insn_sanity.c>
#undef main

#include "insn_util.h"

static void test_many_prefixes (hegel_testcase *tc)
{
  unsigned char pool[8] = { 0x26, 0x2e, 0x36, 0x3e, 0x64, 0x65, 0x66, 0x67 };
  unsigned char buf[MAX_INSN_SIZE];
  char note[128];
  struct insn insn;
  int mode64 = HEGEL_DRAW_BOOL ();
  int k = hegel_draw_int (tc, 0, 8);
  int i, ret;

  /* the first k of a drawn permutation of the pool */
  for (i = 0; i < k; i++) {
    int j = hegel_draw_int (tc, i, 7);
    unsigned char t = pool[i];
    pool[i] = pool[j];
    pool[j] = t;
  }
  memset (buf, 0x90, sizeof buf);
  memcpy (buf, pool, (size_t) k);
  buf[k] = 0x90;

  insn_hex (buf, k + 1, note, sizeof note);
  hegel_note (tc, mode64 ? "mode 64" : "mode 32");
  hegel_note (tc, note);

  ret = insn_decode (&insn, buf, k + 1, mode64 ? INSN_MODE_64 : INSN_MODE_32);
  if (ret < 0)
    return;                     /* rejecting it is acceptable */
  HEGEL_ASSERT (insn.length == k + 1,
                "%d distinct prefixes + nop: decode returned 0 with length %d, not %d",
                k, insn.length, k + 1);
  HEGEL_ASSERT (insn.opcode.bytes[0] == 0x90, "opcode %02x, not 90", insn.opcode.bytes[0]);
  HEGEL_ASSERT (insn.prefixes.nbytes == k, "prefix bytes %d, not %d", insn.prefixes.nbytes, k);
}

int main (void)
{
  hegel_run_test_n (test_many_prefixes, 1000);
  return 0;
}
