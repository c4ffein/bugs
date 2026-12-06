/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (robustness / contract, insn_decode):
**   insn_decode(&insn, buf, n, mode) on a heap block of exactly n bytes
**   (n in 1..20, bytes biased toward prefixes/escapes/VEX/REX2 leaders,
**   both INSN_MODE_32 and INSN_MODE_64)
**   - never reads past buf[n-1] (ASan heap-buffer-overflow otherwise);
**   - returns 0, -ENODATA or -EINVAL;
**   - leaves kaddr == buf and kaddr <= next_byte <= buf + min(n, 15);
**   - on success: 1 <= length <= min(n, 15) and next_byte - kaddr == length.
** This is stronger than insn_sanity's own check, which decodes into a
** 30-byte stack buffer padded with NOPs, so a read just past the
** instruction bytes would go unnoticed there.
** Expected: green (every read goes through validate_next). */
#include "hegel_c.h"

#define main insn_sanity_main
#include <insn_sanity.c>
#undef main

#include "insn_util.h"

static void test_bounds (hegel_testcase *tc)
{
  unsigned char src[20];
  char note[128];
  struct insn insn;
  int mode64 = HEGEL_DRAW_BOOL ();
  int n = hegel_draw_int (tc, 1, 20);
  int lim = n < MAX_INSN_SIZE ? n : MAX_INSN_SIZE;
  unsigned char *buf;
  long consumed;
  int ret, len, kaddr_ok;

  insn_draw_buf (tc, src, n);
  insn_hex (src, n, note, sizeof note);
  hegel_note (tc, mode64 ? "mode 64" : "mode 32");
  hegel_note (tc, note);

  buf = malloc ((size_t) n);   /* exact size: ASan redzone right after */
  if (!buf) {
    hegel_health_fail ("malloc failed");
    return;
  }
  memcpy (buf, src, (size_t) n);
  ret = insn_decode (&insn, buf, n, mode64 ? INSN_MODE_64 : INSN_MODE_32);
  kaddr_ok = insn.kaddr == buf;
  consumed = (long) (insn.next_byte - insn.kaddr);
  len = insn.length;
  free (buf);

  HEGEL_ASSERT (ret == 0 || ret == -ENODATA || ret == -EINVAL,
                "unexpected return %d", ret);
  HEGEL_ASSERT (kaddr_ok, "kaddr is not the buffer");
  HEGEL_ASSERT (consumed >= 0 && consumed <= lim,
                "next_byte - kaddr = %ld outside [0, %d] (ret %d)", consumed, lim, ret);
  if (ret == 0) {
    HEGEL_ASSERT (len >= 1 && len <= lim, "length %d outside [1, %d]", len, lim);
    HEGEL_ASSERT (consumed == len, "length %d but next_byte - kaddr = %ld", len, consumed);
  }
}

int main (void)
{
  hegel_run_test_n (test_bounds, 2000);
  return 0;
}
