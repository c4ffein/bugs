/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* In-place decompression (include/linux/lz4.h LZ4_DECOMPRESS_INPLACE_MARGIN, relied on
** by fs/erofs/decompressor.c): a buffer of n + LZ4_DECOMPRESS_INPLACE_MARGIN(c) bytes
** holding the c compressed bytes at its very end decodes, with LZ4_decompress_safe
** from that tail into the buffer's start, to the n original bytes, for blocks from the
** fast compressor (any acceleration) and from HC (any level).  The decoder must never
** overwrite compressed input it has not read yet. */
#include "lz4_gen.h"

static void
test_inplace (hegel_testcase *tc)
{
  unsigned char *src = malloc (70000);
  int n = gen_data (tc, src, 70000);
  int bound = LZ4_compressBound (n);
  char *cmp = malloc (bound);
  void *wrk = malloc (LZ4HC_MEM_COMPRESS);
  int hc = HEGEL_DRAW_BOOL ();
  int param = hc ? HEGEL_DRAW_INT (1, 16) : HEGEL_DRAW_INT (1, 64);
  int c = hc ? LZ4_compress_HC ((char *) src, cmp, n, bound, param, wrk)
             : LZ4_compress_fast ((char *) src, cmp, n, bound, param, wrk);
  if (c <= 0)
    hegel_health_fail ("compression into compressBound failed");

  int total = n + LZ4_DECOMPRESS_INPLACE_MARGIN (c);
  if (total < c)
    total = c;                          /* incompressible tiny inputs: c > n + margin */
  char *buf = malloc (total);
  memcpy (buf + total - c, cmp, c);
  note_sizes (tc, "n, compressed, buffer", n, c, total);

  int r = LZ4_decompress_safe (buf + total - c, buf, c, n);
  HEGEL_ASSERT (r == n, "in-place decode returned %d, expected %d (%s, param %d)", r, n,
                hc ? "HC" : "fast", param);
  int at = first_diff (src, (unsigned char *) buf, n);
  HEGEL_ASSERT (at < 0, "in-place output differs at byte %d", at);
  LZ4_ASSERTS_CLEAN ();
  free (buf); free (wrk); free (cmp); free (src);
}

int
main (void)
{
  hegel_run_test_n (test_inplace, 1000);
  return 0;
}
