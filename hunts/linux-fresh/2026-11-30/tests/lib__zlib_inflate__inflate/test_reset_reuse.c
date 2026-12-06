/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflateReset(), then
**            zlib_inflate() on the reused stream
** Property:  whatever a stream was used for before (a stream abandoned
**            half-way, a corrupt one that ended in Z_DATA_ERROR, a complete
**            one), after zlib_inflateReset() it behaves like a freshly
**            initialised one:
**              - total_in, total_out are 0 and msg is NULL;
**              - a valid stream then decodes to exactly its bytes with
**                Z_STREAM_END;
**              - the previous stream's output is gone from the window: a
**                stream whose first match reaches back before its own first
**                byte is refused with Z_DATA_ERROR after delivering only the
**                literals that precede that match
** Contract:  include/linux/zlib.h:561-569 ("This function is equivalent to
**            inflateEnd followed by inflateInit, but does not free and
**            reallocate all the internal decompression state.  The stream
**            will keep attributes that may have been set by inflateInit2");
**            callers that keep one stream for every object they decompress:
**            drivers/block/zram/backend_deflate.c:145-155,
**            fs/pstore/platform.c:612-630, fs/cramfs/uncompress.c:41-48,
**            drivers/net/ppp/ppp_deflate.c:368 and :385
** Inputs:    windowBits 8..15 or -8..-15, kept across the reset.  Before:
**            0..64 arbitrary bytes, or a valid generated stream cut at a
**            drawn length (possibly whole), in drawn chunks.  After: a
**            valid generated stream, or a fixed-code block of 0..40 literals
**            followed by a match 1..3 bytes further back than the literals
**            go, in drawn chunks
** Would catch: a field zlib_inflateReset() forgets (state->last still set:
**            the new stream ends after its first block; whave / write not
**            cleared: stale history satisfies an invalid distance and old
**            data leaks into the new output; hold / bits not cleared: the
**            first code is misread; mode left at BAD)
** Artifact risk: none known.  The "reaches back too far" stream is invalid
**            on a fresh stream by RFC 1951 3.2.3 ("a distance cannot refer
**            past the beginning of the output stream"), independently of
**            window size and chunking: inflate.c:666 and inffast.c:182
**            compare the distance with the history actually available. */

#include "common.h"

static void prop_reset_reuse (hegel_testcase *tc)
{
  const zt_shape sh_before = { .max_syms = 30, .max_rep = 40, .stored_max = 1500 };
  const zt_shape sh_after = { .max_syms = 30, .max_rep = 20, .stored_max = 800 };
  int          dec_wbits = hegel_draw_int (tc, 8, 15);
  int          wrap = hegel_draw_bool (tc) ? 1 : 0;
  int          window_bits = wrap ? dec_wbits : -dec_wbits;
  zt_inflater  z;
  zt_chunking  ck;
  zt_run       r;
  uint8_t     *in, *acc;
  size_t       in_len, acc_cap;
  int          rc;
  char         note[120];

  zt_inflater_init (&z, window_bits, hegel_draw_int (tc, 0, 255));

  /* ---- earlier use of the stream; its outcome does not matter ---- */
  if (hegel_draw_bool (tc)) {
    uint8_t junk[64];
    int     got = hegel_draw_bytes (tc, 0, 64, junk, 64);

    in_len = (size_t) got;
    in = zt_exact_copy (junk, in_len);
    acc_cap = 64u * 1032u + 64u;        /* deflate cannot expand further */
  } else {
    zt_stream s;

    zt_gen_stream (tc, &s, wrap, hegel_draw_int (tc, 8, dec_wbits), 3, &sh_before, 24u * 1024u);
    in_len = hegel_draw_usize (tc, 0, s.comp_len);
    in = zt_exact_copy (s.comp, in_len);
    acc_cap = s.plain_len + 64;
  }
  acc = zt_malloc (acc_cap);
  ck = zt_draw_chunking (tc);
  r = zt_inflate_run (tc, &z.strm, in, in_len, acc, acc_cap, ck, Z_NO_FLUSH);
  snprintf (note, sizeof (note), "before the reset: %zu bytes in, %zu bytes out, result %d",
            in_len, r.out_len, r.ret);
  hegel_note (tc, note);
  HEGEL_ASSERT (r.ret != ZT_STUCK, "inflate did not settle on the first stream");
  free (acc);
  free (in);

  /* ---- reset ---- */
  rc = zlib_inflateReset (&z.strm);
  HEGEL_ASSERT_EQ (rc, Z_OK, "zlib_inflateReset");
  HEGEL_ASSERT_EQ (z.strm.total_in, 0, "total_in after reset");
  HEGEL_ASSERT_EQ (z.strm.total_out, 0, "total_out after reset");
  HEGEL_ASSERT (z.strm.msg == NULL, "msg after reset: %s", z.strm.msg);

  /* ---- the stream must now be as good as new ---- */
  ck = zt_draw_chunking (tc);
  if (hegel_draw_bool (tc)) {
    /* literals, then a match that starts before the stream's first byte */
    zt_sym  syms[41];
    uint8_t lits[40];
    zt_bw   w;
    int     nlit = hegel_draw_bytes (tc, 0, 40, lits, 40), i;
    int     beyond = hegel_draw_int (tc, 1, 3);
    int     mlen = hegel_draw_int (tc, 3, 258);

    for (i = 0; i < nlit; i++) {
      syms[i].len = lits[i];
      syms[i].dist = 0;
      syms[i].alt = 0;
    }
    syms[nlit].len = (uint16_t) mlen;
    syms[nlit].dist = (uint16_t) (nlit + beyond);
    syms[nlit].alt = 0;

    memset (&w, 0, sizeof (w));
    w.cap = 256;
    w.buf = hegel_alloc (tc, w.cap);
    if (wrap)
      zt_emit_zlib_header (&w, 8, 0);
    zt_emit_fixed_block (&w, syms, nlit + 1, 1);
    zt_bw_align (&w);
    in_len = w.nbits >> 3;
    in = zt_exact_copy (w.buf, in_len);
    acc_cap = (size_t) nlit + 300;
    acc = zt_malloc (acc_cap);
    snprintf (note, sizeof (note), "after the reset: %d literals, then a match at distance %d",
              nlit, nlit + beyond);
    hegel_note (tc, note);

    r = zt_inflate_run (tc, &z.strm, in, in_len, acc, acc_cap, ck, Z_NO_FLUSH);
    HEGEL_ASSERT (r.ret == Z_DATA_ERROR,
                  "a match %d bytes before the start of the stream was not refused: result %d, "
                  "%zu bytes out (the earlier stream's data is still in the window?)",
                  beyond, r.ret, r.out_len);
    HEGEL_ASSERT_EQ (r.out_len, (size_t) nlit, "bytes delivered before the refused match");
    HEGEL_ASSERT_BYTES_EQ (acc, lits, (size_t) nlit);
  } else {
    zt_stream s;

    zt_gen_stream (tc, &s, wrap, hegel_draw_int (tc, 8, dec_wbits), 3, &sh_after, 24u * 1024u);
    zt_note_stream (tc, &s, window_bits);
    in_len = s.comp_len;
    in = zt_exact_copy (s.comp, in_len);
    acc_cap = s.plain_len + 64;
    acc = zt_malloc (acc_cap);

    r = zt_inflate_run (tc, &z.strm, in, in_len, acc, acc_cap, ck, Z_NO_FLUSH);
    HEGEL_ASSERT (r.ret == Z_STREAM_END,
                  "a valid stream after zlib_inflateReset ended with %d (%s): %zu of %zu bytes out",
                  r.ret, z.strm.msg != NULL ? z.strm.msg : "no msg", r.out_len, s.plain_len);
    HEGEL_ASSERT_EQ (r.out_len, s.plain_len);
    HEGEL_ASSERT_BYTES_EQ (acc, s.plain, s.plain_len);
    HEGEL_ASSERT_EQ (z.strm.total_in, s.comp_len, "total_in counts from the reset");
    HEGEL_ASSERT_EQ (z.strm.total_out, s.plain_len, "total_out counts from the reset");
    if (wrap)
      HEGEL_ASSERT_EQ (z.strm.adler, zt_adler32 (s.plain, s.plain_len));
  }

  zt_inflater_free (&z);
  free (acc);
  free (in);
}

int main (void)
{
  hegel_run_test_n (prop_reset_reuse, 1000);
  return 0;
}
