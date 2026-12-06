/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* LZ4_decompress_safe_partial on valid blocks (include/linux/lz4.h): with
** targetOutputSize t <= maxDecompressedSize cap, it returns r with
** min(t, n) <= r <= min(cap, n) ("tries to stop as soon as targetOutputSize has been
** reached", "necessarily <= maxDecompressedSize"), and out[0, r) is the input's
** prefix.  When cap >= n it may decode everything; it never fails on a valid block. */
#include "lz4_gen.h"

static void
test_partial (hegel_testcase *tc)
{
  unsigned char *src = malloc (20000);
  int n = gen_data (tc, src, 20000);
  int bound = LZ4_compressBound (n);
  char *cmp = malloc (bound);
  void *wrk = malloc (LZ4HC_MEM_COMPRESS);
  int c = HEGEL_DRAW_BOOL () ? LZ4_compress_default ((char *) src, cmp, n, bound, wrk)
                             : LZ4_compress_HC ((char *) src, cmp, n, bound, 9, wrk);
  if (c <= 0)
    hegel_health_fail ("compression into compressBound failed");

  int cap = HEGEL_DRAW_INT (0, n + 64);
  int t = HEGEL_DRAW_INT (0, cap);
  note_sizes (tc, "n, cap, target", n, cap, t);
  unsigned char *out = malloc (cap ? cap : 1);
  int r = LZ4_decompress_safe_partial (cmp, (char *) out, c, t, cap);

  int lo = t < n ? t : n, hi = cap < n ? cap : n;
  HEGEL_ASSERT (r >= lo && r <= hi, "returned %d, expected in [%d, %d]", r, lo, hi);
  if (r > 0) {
    int at = first_diff (src, out, r);
    HEGEL_ASSERT (at < 0, "partial output differs at byte %d", at);
  }
  LZ4_ASSERTS_CLEAN ();
  free (out); free (wrk); free (cmp); free (src);
}

int
main (void)
{
  hegel_run_test_n (test_partial, 1500);
  return 0;
}
