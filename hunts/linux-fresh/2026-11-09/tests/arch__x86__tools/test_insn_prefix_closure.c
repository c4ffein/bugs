/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract, insn_decode): the decoded length is exactly what the
** decoder needed.  If insn_decode(buf, n) succeeds with length L, then
**   - insn_decode(buf, L) succeeds and decodes the same fields (it never
**     depended on a byte past the instruction), and
**   - insn_decode(buf, L - 1) fails (every one of the L bytes was needed).
** Bytes are biased toward prefixes, escapes and VEX/EVEX/XOP/REX2 leaders,
** both modes, n in 1..15.  Only the emulate-prefix probe (ud2 + "xen" /
** "kvm") peeks without failing; it is 5 bytes at the start, so it cannot
** break either half.
** Expected: green. */
#include "hegel_c.h"

#define main insn_sanity_main
#include <insn_sanity.c>
#undef main

#include "insn_util.h"

static void test_prefix_closure (hegel_testcase *tc)
{
  unsigned char buf[16];
  char note[128];
  struct insn full, exact, shorter;
  int mode64 = HEGEL_DRAW_BOOL ();
  enum insn_mode mode = mode64 ? INSN_MODE_64 : INSN_MODE_32;
  int n = hegel_draw_int (tc, 1, 15);
  int ret, ret2, ret3, len;
  const char *diff;

  memset (buf, 0, sizeof buf);
  insn_draw_buf (tc, buf, n);
  insn_hex (buf, n, note, sizeof note);
  hegel_note (tc, mode64 ? "mode 64" : "mode 32");
  hegel_note (tc, note);

  ret = insn_decode (&full, buf, n, mode);
  if (ret != 0)
    return;                     /* nothing to check on undecodable input */
  len = full.length;
  HEGEL_ASSERT (len >= 1 && len <= n, "length %d with n = %d", len, n);

  ret2 = insn_decode (&exact, buf, len, mode);
  HEGEL_ASSERT (ret2 == 0, "decode(buf, n=%d) gave length %d, decode(buf, %d) returned %d",
                n, len, len, ret2);
  diff = insn_diff (&full, &exact, 1);
  HEGEL_ASSERT (diff == NULL, "decode(buf, %d) and decode(buf, %d) differ in %s",
                n, len, diff ? diff : "");

  ret3 = insn_decode (&shorter, buf, len - 1, mode);
  HEGEL_ASSERT (ret3 < 0, "length %d, yet decode(buf, %d) succeeded with length %d",
                len, len - 1, shorter.length);
}

int main (void)
{
  hegel_run_test_n (test_prefix_closure, 2000);
  return 0;
}
