/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Streaming round-trip: LZ4_compress_fast_continue / LZ4_loadDict / LZ4_saveDict, decoded with
** LZ4_setStreamDecode / LZ4_decompress_safe_continue / LZ4_decompress_safe_usingDict,
** with the decoder's memory laid out like the encoder's (the API's rule).  Modes:
**   0 prefix:   blocks back to back in one buffer (history crosses the 64 KB window);
**   1 separate: every block in its own buffer, all kept alive (external dictionary);
**   2 dict:     a loaded dictionary (0..70 KB), then separate buffers;
**   3 saveDict: back-to-back blocks, then the dictionary saved to a small buffer of
**               drawn size, then one more block from a fresh buffer.
** Blocks are fresh data or copies of earlier history, so matches cross blocks.
** Every block must compress (capacity = compressBound) and decode to itself; the
** saved dictionary is at most min(size, 64 KB) bytes and equals the tail of the
** history. */
#include "lz4_gen.h"

#define BLK 12000
#define NBLK 12

static int
draw_block (hegel_testcase *tc, unsigned char *dst, const unsigned char *from, int from_len)
{
  if (from_len > 0 && HEGEL_DRAW_INT (0, 2) == 0) {   /* copy of earlier history */
    int s = HEGEL_DRAW_INT (0, from_len - 1);
    int l = HEGEL_DRAW_INT (1, from_len - s < BLK ? from_len - s : BLK);
    memcpy (dst, from + s, l);
    return l;
  }
  return gen_data (tc, dst, BLK);
}

static void
test_stream (hegel_testcase *tc)
{
  int mode = HEGEL_DRAW_INT (0, 3);
  int nblk = HEGEL_DRAW_INT (1, NBLK);
  int param = HEGEL_DRAW_INT (1, 8);
  LZ4_stream_t *st = malloc (sizeof *st);
  LZ4_resetStream (st);
  LZ4_streamDecode_t sd;
  unsigned char *hin = malloc ((size_t) BLK * (NBLK + 1));
  unsigned char *hout = malloc ((size_t) BLK * (NBLK + 1));
  unsigned char *bin[NBLK + 1] = { 0 }, *bout[NBLK + 1] = { 0 };
  unsigned char *dict = NULL;
  int dsz = 0, pos = 0, prevn = 0;
  note_sizes (tc, "mode, blocks, level/acceleration", mode, nblk, param);

  if (mode == 2) {
    dsz = HEGEL_DRAW_BOOL () ? HEGEL_DRAW_INT (0, 100) : HEGEL_DRAW_INT (0, 70000);
    dict = malloc (dsz ? dsz : 1);
    for (int i = 0; i < dsz; ) {
      int l = gen_data (tc, dict + i, dsz - i);
      if (l == 0) { dict[i] = (unsigned char) i; l = 1; }
      i += l;
    }
    LZ4_loadDict (st, (char *) dict, dsz);
    LZ4_setStreamDecode (&sd, (char *) dict, dsz);
  } else {
    LZ4_setStreamDecode (&sd, NULL, 0);
  }

  for (int b = 0; b < nblk; b++) {
    unsigned char *src, *out;
    int n;
    if (mode == 0 || mode == 3) {
      src = hin + pos;
      n = draw_block (tc, src, hin, pos);
      out = hout + pos;
    } else {
      bin[b] = malloc (BLK);
      if (b == 0)
        n = draw_block (tc, bin[b], dict, dsz);          /* may copy from the dict */
      else if (HEGEL_DRAW_BOOL ())
        n = draw_block (tc, bin[b], bin[b - 1], prevn);  /* may copy from last block */
      else
        n = draw_block (tc, bin[b], NULL, 0);
      src = bin[b];
      bout[b] = malloc (n ? n : 1);
      out = bout[b];
    }
    int bound = LZ4_compressBound (n);
    char *cmp = malloc (bound);
    int c = LZ4_compress_fast_continue (st, (char *) src, cmp, n, bound, param);
    note_sizes (tc, "block, n, compressed", b, n, c);
    HEGEL_ASSERT (c > 0 && c <= bound, "block %d: compress returned %d (bound %d)", b, c,
                  bound);
    int r = LZ4_decompress_safe_continue (&sd, cmp, (char *) out, c, n);
    HEGEL_ASSERT (r == n, "block %d: decompress_safe_continue returned %d, expected %d", b,
                  r, n);
    int at = first_diff (src, out, n);
    HEGEL_ASSERT (at < 0, "block %d differs at byte %d", b, at);
    free (cmp);
    pos += n;
    prevn = n;
  }

  if (mode == 3) {
    int ssz = HEGEL_DRAW_BOOL () ? HEGEL_DRAW_INT (0, 70000) : HEGEL_DRAW_INT (0, 64);
    char *safe = malloc (ssz ? ssz : 1);
    int ret = LZ4_saveDict (st, safe, ssz);
    int lim = ssz < 65536 ? ssz : 65536;
    if (lim > pos)
      lim = pos;
    note_sizes (tc, "saveDict: size, returned, history", ssz, ret, pos);
    HEGEL_ASSERT (ret >= 0 && ret <= lim, "saveDict returned %d, limit %d", ret, lim);
    if (lim >= 0 && lim > 0)
      HEGEL_ASSERT (ret == lim, "saveDict saved %d bytes, %d available", ret, lim);
    HEGEL_ASSERT (memcmp (safe, hin + pos - ret, ret) == 0,
                  "saved dictionary is not the last %d bytes of history", ret);
    /* the old buffers may now go away: the next block comes from a fresh one */
    unsigned char *src = malloc (BLK);
    int n;
    if (HEGEL_DRAW_BOOL () && ret > 0) {    /* re-send the saved tail: all matches */
      n = ret < BLK ? ret : BLK;
      memcpy (src, safe + ret - n, n);
    } else {
      n = gen_data (tc, src, BLK);
    }
    memset (hin, 0xAA, (size_t) BLK * (NBLK + 1));   /* poison the old input */
    int bound = LZ4_compressBound (n);
    char *cmp = malloc (bound);
    int c = LZ4_compress_fast_continue (st, (char *) src, cmp, n, bound, param);
    HEGEL_ASSERT (c > 0 && c <= bound, "after saveDict: compress returned %d", c);
    unsigned char *out = malloc (n ? n : 1);
    int r = LZ4_decompress_safe_usingDict (cmp, (char *) out, c, n,
                                           (char *) hout + pos - ret, ret);
    HEGEL_ASSERT (r == n, "after saveDict: decompress returned %d, expected %d", r, n);
    int at = first_diff (src, out, n);
    HEGEL_ASSERT (at < 0, "after saveDict: block differs at byte %d", at);
    free (out); free (cmp); free (src); free (safe);
  }
  LZ4_ASSERTS_CLEAN ();
  for (int b = 0; b <= NBLK; b++) { free (bin[b]); free (bout[b]); }
  free (dict); free (hout); free (hin); free (st);
}

int
main (void)
{
  hegel_run_test_n (test_stream, 800);
  return 0;
}
