/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Round-trip, HC compressor (lib/lz4/lz4hc_compress.c).  For any input and any
** compressionLevel in [-3, 20] (doc: values > LZ4HC_MAX_CLEVEL behave as 16; any
** value 1..16 works): with dstCapacity = LZ4_compressBound(n) LZ4_compress_HC
** succeeds, returns <= bound, and LZ4_decompress_safe gives the input back.  The HC
** output also decodes identically through LZ4_decompress_fast with the original
** size, which must report consuming exactly the compressed size. */
#include "lz4_gen.h"

#define MAXN 70000

static void
test_hc_roundtrip (hegel_testcase *tc)
{
  unsigned char *src = malloc (MAXN);
  int n = gen_data (tc, src, MAXN);
  int level = HEGEL_DRAW_INT (-3, 20);
  int bound = LZ4_compressBound (n);
  char *dst = malloc (bound);
  void *wrk = malloc (LZ4HC_MEM_COMPRESS);
  note_sizes (tc, "n, bound, level", n, bound, level);

  int c = LZ4_compress_HC ((char *) src, dst, n, bound, level, wrk);
  HEGEL_ASSERT (c > 0 && c <= bound, "LZ4_compress_HC returned %d (bound %d)", c, bound);

  unsigned char *out = malloc (n ? n : 1);
  int d = LZ4_decompress_safe (dst, (char *) out, c, n);
  HEGEL_ASSERT (d == n, "decompress_safe returned %d, expected %d", d, n);
  int at = first_diff (src, out, n);
  HEGEL_ASSERT (at < 0, "HC round trip differs at byte %d", at);

  memset (out, 0, n ? n : 1);
  int f = LZ4_decompress_fast (dst, (char *) out, n);
  HEGEL_ASSERT (f == c, "decompress_fast consumed %d, compressed size %d", f, c);
  at = first_diff (src, out, n);
  HEGEL_ASSERT (at < 0, "decompress_fast output differs at byte %d", at);
  LZ4_ASSERTS_CLEAN ();
  free (out); free (wrk); free (dst); free (src);
}

int
main (void)
{
  hegel_run_test_n (test_hc_roundtrip, 600);
  return 0;
}
