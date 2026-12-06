/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* LZ4_compress_destSize: fill a target-sized buffer with as much input as fits.
** Contract (include/linux/lz4.h): returns the number of bytes written into dest
** (<= targetDestSize, which ASan enforces: dest is malloc'd to exactly that), and
** updates *sourceSizePtr to the number of input bytes consumed (<= the input size).
** The output decompresses to exactly that prefix of the input; when the whole input
** is consumed the result is a complete block; 0 is returned only if nothing fit. */
#include "lz4_gen.h"

#define MAXN 20000

static void
test_destsize (hegel_testcase *tc)
{
  unsigned char *src = malloc (MAXN);
  int n = gen_data (tc, src, MAXN);
  int bound = LZ4_compressBound (n);
  int target = HEGEL_DRAW_INT (0, bound + 16);
  char *dst = malloc (target ? target : 1);
  void *wrk = malloc (LZ4_MEM_COMPRESS);
  int consumed = n;
  note_sizes (tc, "n, target, bound", n, target, bound);

  int c = LZ4_compress_destSize ((char *) src, dst, &consumed, target, wrk);
  note_sizes (tc, "written, consumed, -", c, consumed, 0);

  HEGEL_ASSERT (c >= 0 && c <= target, "returned %d for target %d", c, target);
  HEGEL_ASSERT (consumed >= 0 && consumed <= n, "consumed %d of %d", consumed, n);
  if (target >= bound)
    HEGEL_ASSERT (consumed == n && (c > 0 || n == 0 || target == 0),
                  "target %d >= bound %d but consumed only %d of %d", target, bound,
                  consumed, n);
  if (c > 0) {
    unsigned char *out = malloc (consumed ? consumed : 1);
    int d = LZ4_decompress_safe (dst, (char *) out, c, consumed);
    HEGEL_ASSERT (d == consumed, "decompressed %d bytes, consumed %d", d, consumed);
    int at = first_diff (src, out, consumed);
    HEGEL_ASSERT (at < 0, "decoded prefix differs at byte %d", at);
    free (out);
  }
  LZ4_ASSERTS_CLEAN ();
  free (wrk); free (dst); free (src);
}

int
main (void)
{
  hegel_run_test_n (test_destsize, 1500);
  return 0;
}
