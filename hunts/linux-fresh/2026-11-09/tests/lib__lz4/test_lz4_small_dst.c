/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Bounded output (limitedOutput paths of both compressors): with a destination
** buffer smaller than LZ4_compressBound(n) (malloc'd to exactly that size, so ASan sees
** any write past it), LZ4_compress_default / LZ4_compress_fast / LZ4_compress_HC
** either fail (return 0) or return c <= capacity, and then the c bytes decompress to
** the input. */
#include "lz4_gen.h"

#define MAXN 20000

static void
test_small_dst (hegel_testcase *tc)
{
  unsigned char *src = malloc (MAXN);
  int n = gen_data (tc, src, MAXN);
  int bound = LZ4_compressBound (n);
  int cap = HEGEL_DRAW_BOOL () ? HEGEL_DRAW_INT (0, bound)
                               : bound - HEGEL_DRAW_INT (0, bound < 32 ? bound : 32);
  int which = HEGEL_DRAW_INT (0, 2);
  int arg = which == 1 ? HEGEL_DRAW_INT (1, 100) : HEGEL_DRAW_INT (1, 12);
  note_sizes (tc, "n, cap, compressor (0 default, 1 fast, 2 HC)", n, cap, which);

  char *dst = malloc (cap ? cap : 1);
  void *wrk = malloc (LZ4HC_MEM_COMPRESS > LZ4_MEM_COMPRESS ? LZ4HC_MEM_COMPRESS
                                                            : LZ4_MEM_COMPRESS);
  int c;
  if (which == 0)
    c = LZ4_compress_default ((char *) src, dst, n, cap, wrk);
  else if (which == 1)
    c = LZ4_compress_fast ((char *) src, dst, n, cap, arg, wrk);
  else
    c = LZ4_compress_HC ((char *) src, dst, n, cap, arg, wrk);
  HEGEL_ASSERT (c >= 0 && c <= cap, "compress returned %d with capacity %d", c, cap);
  if (c > 0) {
    unsigned char *out = malloc (n ? n : 1);
    int d = LZ4_decompress_safe (dst, (char *) out, c, n);
    HEGEL_ASSERT (d == n, "output fitting in %d bytes decompresses to %d, not %d", cap, d, n);
    int at = first_diff (src, out, n);
    HEGEL_ASSERT (at < 0, "differs at byte %d", at);
    free (out);
  }
  LZ4_ASSERTS_CLEAN ();
  free (wrk); free (dst); free (src);
}

int
main (void)
{
  hegel_run_test_n (test_small_dst, 1500);
  return 0;
}
