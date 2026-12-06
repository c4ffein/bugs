/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflate() (the byte-by-byte
**            state machine) against lib/zlib_inflate/inffast.c inflate_fast()
**            (what the same stream goes through when a call has >= 6 bytes
**            of input and >= 258 bytes of output space)
** Property:  for ANY input bytes, inflating in one call with all the input
**            and all the output space, and inflating the same bytes in drawn
**            chunks, give the same verdict (end of stream / data error /
**            needs a dictionary / needs more input), the same output bytes,
**            and at the end of a stream the same number of consumed bytes;
**            a third run with a smaller window (windowBits 8..14) gives
**            either the same result or Z_DATA_ERROR after a prefix of the
**            same output; and no run reads or writes outside its buffers
**            (ASan)
** Contract:  inflate.c:320-323 ("inflate() always writes as much as possible
**            to strm->next_out, given the space available and the provided
**            input"); include/linux/zlib.h:78-79 ("the library should never
**            crash even in case of corrupted input"); zlib.h:343-361 (a
**            call resumes where the previous one stopped)
** Inputs:    untrusted by nature: on-disk and on-wire data (fs/btrfs/zlib.c,
**            fs/squashfs/zlib_wrapper.c, fs/jffs2/compr_zlib.c,
**            fs/erofs/decompressor_deflate.c, drivers/net/ppp/ppp_deflate.c,
**            crypto/deflate.c).  Either 0..160 arbitrary bytes as a raw
**            stream, or a valid generated stream with up to three mutations
**            (bit flip, byte overwrite, truncation).  windowBits is 15 / -15
**            in the two runs that are compared for equality
** Would catch: inflate_fast and the LEN..MATCH states disagreeing on a
**            corrupt code (one reports an error, the other writes bytes); a
**            distance check that depends on where the call boundary fell; a
**            state resumed with stale `extra`, `length` or `offset` after
**            running out of input; an out-of-bounds read in a table lookup
**            reached only through invalid code lengths
** Artifact risk: with a window smaller than 32K the verdict legitimately
**            depends on chunking (a distance beyond the window is served
**            from the output of the same call or refused), so the two runs
**            compared for equality use the full window, where the reachable
**            history is the same, and the small-window run is only held to
**            "same, or refused earlier".  A
**            mutated stream can expand without bound in theory: output is
**            capped at 1 MiB per run and only the common prefix is compared
**            when a run hits the cap. */

#include "common.h"

#define ZT_DIFF_OUT_CAP  ((size_t) 1 << 20)

/* Up to three mutations of buf[0..len); returns the new length. */
static size_t zt_mutate (hegel_testcase *tc, uint8_t *buf, size_t len)
{
  int nmut = hegel_draw_int (tc, 0, 3);

  while (nmut-- > 0 && len > 0) {
    size_t pos = hegel_draw_usize (tc, 0, len - 1);

    switch (hegel_draw_int (tc, 0, 2)) {
    case 0:
      buf[pos] ^= (uint8_t) (1u << hegel_draw_int (tc, 0, 7));
      break;
    case 1:
      buf[pos] = (uint8_t) hegel_draw_int (tc, 0, 255);
      break;
    default:
      len = pos;
      break;
    }
  }
  return len;
}

static const char *zt_msg (const z_stream *strm)
{
  return strm->msg != NULL ? strm->msg : "(no msg)";
}

static void prop_chunking_differential (hegel_testcase *tc)
{
  const zt_shape    sh = { .max_syms = 30, .max_rep = 4, .stored_max = 300 };
  const zt_chunking whole = { 0, 0, 0, 0 };
  zt_chunking  ck;
  zt_inflater  za, zb, zs;
  zt_run       ra, rb, rs;
  uint8_t     *in, *acc_a, *acc_b;
  size_t       in_len, common;
  int          wrap = 0, window_bits, flush, small_bits;
  char         note[120];

  if (hegel_draw_bool (tc)) {
    zt_stream s;
    uint8_t  *work;

    wrap = hegel_draw_bool (tc) ? 1 : 0;
    zt_gen_stream (tc, &s, wrap, hegel_draw_int (tc, 8, 15), 3, &sh, 16u * 1024u);
    work = hegel_alloc (tc, s.comp_len + 1);
    memcpy (work, s.comp, s.comp_len);
    in_len = zt_mutate (tc, work, s.comp_len);
    in = zt_exact_copy (work, in_len);
  } else {
    uint8_t raw[160];
    int     got = hegel_draw_bytes (tc, 0, 160, raw, 160);

    in_len = (size_t) got;
    in = zt_exact_copy (raw, in_len);
  }
  window_bits = wrap ? MAX_WBITS : -MAX_WBITS;
  ck = zt_draw_chunking (tc);
  flush = hegel_draw_bool (tc) ? Z_SYNC_FLUSH : Z_NO_FLUSH;
  snprintf (note, sizeof (note), "%zu input bytes, windowBits %d, chunking in %d/%d out %d/%d",
            in_len, window_bits, ck.in_mode, ck.in_k, ck.out_mode, ck.out_k);
  hegel_note (tc, note);

  acc_a = zt_malloc (ZT_DIFF_OUT_CAP);
  acc_b = zt_malloc (ZT_DIFF_OUT_CAP);

  zt_inflater_init (&za, window_bits, 0x00);
  ra = zt_inflate_run (tc, &za.strm, in, in_len, acc_a, ZT_DIFF_OUT_CAP, whole, flush);
  zt_inflater_init (&zb, window_bits, 0xFF);
  rb = zt_inflate_run (tc, &zb.strm, in, in_len, acc_b, ZT_DIFF_OUT_CAP, ck, flush);

  HEGEL_ASSERT (ra.ret != ZT_STUCK && rb.ret != ZT_STUCK,
                "inflate did not settle: one call %d, chunked %d", ra.ret, rb.ret);
  common = ra.out_len < rb.out_len ? ra.out_len : rb.out_len;
  HEGEL_ASSERT_BYTES_EQ (acc_a, acc_b, common, "output of one call against chunked calls");

  if (ra.ret != ZT_CAPPED && rb.ret != ZT_CAPPED) {
    HEGEL_ASSERT (ra.ret == rb.ret,
                  "verdicts differ: one call %d (%s), chunked %d (%s); output %zu vs %zu bytes",
                  ra.ret, zt_msg (&za.strm), rb.ret, zt_msg (&zb.strm), ra.out_len, rb.out_len);
    HEGEL_ASSERT_EQ (ra.out_len, rb.out_len, "bytes produced (verdict %d)", ra.ret);
    HEGEL_ASSERT_EQ (za.strm.total_out, zb.strm.total_out);
    if (ra.ret == Z_STREAM_END)
      HEGEL_ASSERT_EQ (ra.in_used, rb.in_used, "bytes consumed up to the end of the stream");
    if (ra.ret == Z_DATA_ERROR)
      HEGEL_ASSERT (za.strm.msg != NULL && zb.strm.msg != NULL
                    && strcmp (za.strm.msg, zb.strm.msg) == 0,
                    "same data error expected: one call \"%s\", chunked \"%s\"",
                    zt_msg (&za.strm), zt_msg (&zb.strm));
  }

  /* Third run, same bytes, a smaller window (acc_b is reused).  A window
  ** that is too small for the stream may only turn into Z_DATA_ERROR
  ** (zlib.h:531-533): whatever comes out before that is the same data. */
  small_bits = hegel_draw_int (tc, 8, 14);
  ck = zt_draw_chunking (tc);
  zt_inflater_init (&zs, wrap ? small_bits : -small_bits, 0x5A);
  rs = zt_inflate_run (tc, &zs.strm, in, in_len, acc_b, ZT_DIFF_OUT_CAP, ck, flush);
  HEGEL_ASSERT (rs.ret != ZT_STUCK, "inflate did not settle with windowBits %d", small_bits);
  common = ra.out_len < rs.out_len ? ra.out_len : rs.out_len;
  HEGEL_ASSERT_BYTES_EQ (acc_a, acc_b, common, "output with windowBits 15 against windowBits %d",
                         small_bits);
  if (ra.ret != ZT_CAPPED && rs.ret != ZT_CAPPED) {
    HEGEL_ASSERT (rs.ret == ra.ret || rs.ret == Z_DATA_ERROR,
                  "windowBits %d gave %d (%s) where windowBits 15 gave %d", small_bits, rs.ret,
                  zt_msg (&zs.strm), ra.ret);
    HEGEL_ASSERT_LE (rs.out_len, ra.out_len, "bytes produced with the smaller window");
    if (rs.ret == ra.ret && ra.ret != Z_DATA_ERROR)
      HEGEL_ASSERT_EQ (rs.out_len, ra.out_len, "bytes produced, same verdict %d", ra.ret);
  }

  zt_inflater_free (&za);
  zt_inflater_free (&zb);
  zt_inflater_free (&zs);
  free (acc_a);
  free (acc_b);
  free (in);
}

int main (void)
{
  hegel_run_test_n (prop_chunking_differential, 2000);
  return 0;
}
