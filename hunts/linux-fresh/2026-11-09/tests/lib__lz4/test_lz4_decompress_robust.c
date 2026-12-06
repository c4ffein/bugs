/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness of the safe decoders on hostile input (doc: "never writes outside of
** output buffer, and never reads outside of input buffer ... protected against
** malicious data packets").  Input: arbitrary bytes, or a valid block with a few
** bytes overwritten / truncated / extended.  Source and destination are malloc'd to
** exactly their sizes (ASan).  For LZ4_decompress_safe, _safe_partial and
** _safe_usingDict (with a drawn dictionary of 0..70 KB placed right before dest or
** apart): the result is negative or in [0, capacity], and no internal assert of
** lz4_decompress.c is violated. */
#include "lz4_gen.h"

static void
test_decompress_robust (hegel_testcase *tc)
{
  int clen;
  unsigned char *in;
  if (HEGEL_DRAW_BOOL ()) {
    clen = HEGEL_DRAW_INT (0, 300);
    in = malloc (clen ? clen : 1);
    hegel_draw_bytes (tc, clen, clen, in, clen ? clen : 1);
  } else {
    unsigned char *src = malloc (8192);
    int n = gen_data (tc, src, 8192);
    int bound = LZ4_compressBound (n);
    char *tmp = malloc (bound);
    void *wrk = malloc (LZ4_MEM_COMPRESS);
    int c = LZ4_compress_default ((char *) src, tmp, n, bound, wrk);
    int extra = HEGEL_DRAW_INT (0, 3) == 0 ? HEGEL_DRAW_INT (1, 16) : 0;
    clen = c + extra - (HEGEL_DRAW_INT (0, 3) == 0 ? HEGEL_DRAW_INT (0, c) : 0);
    if (clen < 0)
      clen = 0;
    in = malloc (clen ? clen : 1);
    for (int i = 0; i < clen; i++)
      in[i] = i < c ? (unsigned char) tmp[i] : (unsigned char) HEGEL_DRAW_INT (0, 255);
    int nmut = HEGEL_DRAW_INT (0, 4);
    for (int k = 0; k < nmut && clen > 0; k++)
      in[HEGEL_DRAW_INT (0, clen - 1)] = (unsigned char) HEGEL_DRAW_INT (0, 255);
    free (wrk); free (tmp); free (src);
  }

  int cap = HEGEL_DRAW_INT (0, 10000);
  int mode = HEGEL_DRAW_INT (0, 2);
  note_sizes (tc, "compressed len, capacity, mode (0 safe, 1 partial, 2 usingDict)", clen,
              cap, mode);

  int ret;
  if (mode == 0) {
    char *out = malloc (cap ? cap : 1);
    ret = LZ4_decompress_safe ((char *) in, out, clen, cap);
    free (out);
  } else if (mode == 1) {
    int target = HEGEL_DRAW_INT (0, cap);
    char *out = malloc (cap ? cap : 1);
    ret = LZ4_decompress_safe_partial ((char *) in, out, clen, target, cap);
    free (out);
  } else {
    int dsz = HEGEL_DRAW_BOOL () ? HEGEL_DRAW_INT (0, 64) : HEGEL_DRAW_INT (0, 70000);
    bool adjacent = HEGEL_DRAW_BOOL ();
    if (adjacent) {
      /* dictionary immediately before dest: the prefix (withPrefix64k) path */
      char *both = malloc ((size_t) dsz + cap + 1);
      memset (both, 'd', dsz);
      ret = LZ4_decompress_safe_usingDict ((char *) in, both + dsz, clen, cap, both, dsz);
      free (both);
    } else {
      char *dict = malloc (dsz ? dsz : 1);
      char *out = malloc (cap ? cap : 1);
      memset (dict, 'd', dsz);
      ret = LZ4_decompress_safe_usingDict ((char *) in, out, clen, cap, dict, dsz);
      free (out); free (dict);
    }
  }
  HEGEL_ASSERT (ret <= cap, "decoder returned %d with capacity %d", ret, cap);
  LZ4_ASSERTS_CLEAN ();
  free (in);
}

int
main (void)
{
  hegel_run_test_n (test_decompress_robust, 3000);
  return 0;
}
