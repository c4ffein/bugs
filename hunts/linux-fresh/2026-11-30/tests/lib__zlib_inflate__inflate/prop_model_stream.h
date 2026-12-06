/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* The property and main() of test_model_stream.c and
** test_model_stream_generic_unaligned.c: the same test built against the two
** variants of inffast.c's match copy.  See test_model_stream.c for the
** contract. */
#ifndef ZT_PROP_MODEL_STREAM_H
#define ZT_PROP_MODEL_STREAM_H

#include "common.h"

/* Above twice the largest window, so a 32K window wraps within one case. */
#define ZT_MODEL_PLAIN_CAP  (80u * 1024u)

static void prop_model_stream (hegel_testcase *tc)
{
  const zt_shape sh = { .max_syms = 40, .max_rep = 150, .stored_max = 2000 };
  int          dec_wbits = hegel_draw_int (tc, 8, 15);
  int          enc_wbits = hegel_draw_int (tc, 8, dec_wbits);
  int          wrap = hegel_draw_bool (tc) ? 1 : 0;
  int          window_bits = wrap ? dec_wbits : -dec_wbits;
  zt_stream    s;
  zt_chunking  ck;
  zt_inflater  z;
  zt_run       r;
  uint8_t      tail[8], spare[4];
  uint8_t     *in, *acc;
  size_t       in_len, acc_cap, i;
  unsigned long left_in;
  int          ntail, flush, fill, rc;

  zt_gen_stream (tc, &s, wrap, enc_wbits, 5, &sh, ZT_MODEL_PLAIN_CAP);
  /* Bytes that follow the stream in the caller's buffer (the gzip trailer
  ** in lib/decompress_inflate.c, the next record elsewhere): not inflate's. */
  ntail = hegel_draw_bytes (tc, 0, 8, tail, 8);
  ck = zt_draw_chunking (tc);
  flush = hegel_draw_bool (tc) ? Z_SYNC_FLUSH : Z_NO_FLUSH;
  fill = hegel_draw_int (tc, 0, 255);
  zt_note_stream (tc, &s, window_bits);

  in_len = s.comp_len + (size_t) ntail;
  in = zt_malloc (in_len);
  for (i = 0; i < s.comp_len; i++)
    in[i] = s.comp[i];
  for (i = 0; i < (size_t) ntail; i++)
    in[s.comp_len + i] = tail[i];
  acc_cap = s.plain_len + 64;
  acc = zt_malloc (acc_cap);

  zt_inflater_init (&z, window_bits, fill);
  r = zt_inflate_run (tc, &z.strm, in, in_len, acc, acc_cap, ck, flush);

  HEGEL_ASSERT (r.ret == Z_STREAM_END,
                "a valid stream ended with %d (%s) after %d calls: %zu of %zu bytes out, "
                "%zu of %zu bytes in",
                r.ret, z.strm.msg != NULL ? z.strm.msg : "no msg", r.calls,
                r.out_len, s.plain_len, r.in_used, s.comp_len);
  HEGEL_ASSERT_EQ (r.out_len, s.plain_len, "bytes produced");
  HEGEL_ASSERT_BYTES_EQ (acc, s.plain, s.plain_len, "decoded bytes against the generator's");
  HEGEL_ASSERT_EQ (r.in_used, s.comp_len,
                   "bytes consumed: the %d bytes after the stream are not inflate's", ntail);
  HEGEL_ASSERT_EQ (z.strm.total_in, s.comp_len);
  HEGEL_ASSERT_EQ (z.strm.total_out, s.plain_len);
  if (wrap)
    HEGEL_ASSERT_EQ (z.strm.adler, zt_adler32 (s.plain, s.plain_len),
                     "strm->adler after a zlib stream");

  /* DONE: "finished check, done -- remain here until reset" (inflate.h). */
  left_in = z.strm.avail_in;
  z.strm.next_out = spare;
  z.strm.avail_out = sizeof (spare);
  rc = zlib_inflate (&z.strm, flush);
  HEGEL_ASSERT_EQ (rc, Z_STREAM_END, "inflate called again after Z_STREAM_END");
  HEGEL_ASSERT_EQ (z.strm.avail_out, sizeof (spare), "output after the end of the stream");
  HEGEL_ASSERT_EQ (z.strm.avail_in, left_in, "input consumed after the end of the stream");

  zt_inflater_free (&z);
  free (acc);
  free (in);
}

int main (void)
{
  hegel_run_test_n (prop_model_stream, 1500);
  return 0;
}

#endif /* ZT_PROP_MODEL_STREAM_H */
