/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Round-trip, fast compressor (lib/lz4/lz4_compress.c + lz4_decompress.c).
** For any input of 0..~70 KB and any acceleration (LZ4_compress_default, or
** LZ4_compress_fast with any acceleration in [-5, INT_MAX]; the kernel, unlike
** upstream LZ4, has no LZ4_ACCELERATION_MAX clamp):
**   - with dst capacity LZ4_compressBound(n) compression succeeds (doc: "guaranteed")
**     and returns at most the bound;
**   - LZ4_decompress_safe of the result into exactly n bytes returns n and gives the
**     input back, with no internal decoder assert violated;
**   - LZ4_decompress_safe into n-1 bytes (n > 0) fails (negative). */
#include "lz4_gen.h"

#define MAXN 70000

static void
test_roundtrip (hegel_testcase *tc)
{
  unsigned char *src = malloc (MAXN);
  int n = gen_data (tc, src, MAXN);
  int bound = LZ4_compressBound (n);
  int accel = HEGEL_DRAW_BOOL () ? 0
              : HEGEL_DRAW_INT (0, 3) ? HEGEL_DRAW_INT (-5, 70000) : HEGEL_DRAW_INT (70000, INT_MAX);
  char *dst = malloc (bound);
  void *wrk = malloc (LZ4_MEM_COMPRESS);
  note_sizes (tc, "n, bound, acceleration (0 = compress_default)", n, bound, accel);

  int c = accel == 0 ? LZ4_compress_default ((char *) src, dst, n, bound, wrk)
                     : LZ4_compress_fast ((char *) src, dst, n, bound, accel, wrk);
  HEGEL_ASSERT (c > 0 && c <= bound, "compress returned %d (bound %d, n %d)", c, bound, n);

  unsigned char *out = malloc (n ? n : 1);
  int d = LZ4_decompress_safe (dst, (char *) out, c, n);
  HEGEL_ASSERT (d == n, "decompress_safe returned %d, expected %d", d, n);
  int at = first_diff (src, out, n);
  HEGEL_ASSERT (at < 0, "round trip differs at byte %d of %d", at, n);
  if (n > 0) {
    unsigned char *small = malloc (n - 1 ? n - 1 : 1);
    int e = LZ4_decompress_safe (dst, (char *) small, c, n - 1);
    HEGEL_ASSERT (e < 0, "decompressing %d bytes into %d returned %d", n, n - 1, e);
    free (small);
  }
  LZ4_ASSERTS_CLEAN ();
  free (out); free (wrk); free (dst); free (src);
}

int
main (void)
{
  hegel_run_test_n (test_roundtrip, 1500);
  return 0;
}
