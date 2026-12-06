/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflate (strm, Z_FINISH), the
**            single-call use; the hand-over between inflate_fast() (needs
**            258 bytes of space) and the byte-by-byte states near the end of
**            the output buffer
** Property:  one call with the whole valid stream and an output buffer of
**            exactly S bytes: if S >= the decoded size N, it returns
**            Z_STREAM_END having written the N bytes and consumed the whole
**            stream; if S < N, it returns Z_BUF_ERROR having filled the
**            buffer with the first S decoded bytes.  It never writes a byte
**            past S and never reads a byte past the stream (ASan: both
**            buffers are malloc'ed at their exact size)
** Contract:  include/linux/zlib.h:393-402 (Z_FINISH: "avail_out must be large
**            enough to hold all the uncompressed data") and :433 (Z_BUF_ERROR
**            "if there was not enough room in the output buffer when Z_FINISH
**            is used"); inflate.c:320-328 ("always writes as much as
**            possible", "when flush is set to Z_FINISH, inflate() cannot
**            return Z_OK"); lib/zlib_inflate/infutil.c:34-38
**            (zlib_inflate_blob: "after Z_FINISH, only Z_STREAM_END is 'we
**            unpacked it all'"); the same pattern with a caller-sized buffer
**            in fs/pstore/platform.c:630, fs/cramfs/uncompress.c:48,
**            drivers/net/ethernet/broadcom/bnx2x/bnx2x_main.c:6645
** Inputs:    a generated valid stream (raw as zlib_inflate_blob and bnx2x,
**            or zlib-wrapped as cramfs and qed), up to 16 KB of output;
**            S = N + d with d in -3..3 half of the time, else -300..300, so
**            the buffer ends inside, at, or just after the last match
** Would catch: inflate_fast writing into the last 257 bytes without room
**            (its `end` bound off by one); a match copy that ignores `left`;
**            Z_STREAM_END reported with output missing; Z_OK leaking out
**            under Z_FINISH; a read past the last input byte when the final
**            code ends flush with the buffer
** Artifact risk: none known.  The stream is valid by construction (see
**            test_model_stream.c for the generator caveat). */

#include "common.h"

static void prop_exact_output (hegel_testcase *tc)
{
  const zt_shape sh = { .max_syms = 40, .max_rep = 12, .stored_max = 600 };
  int          wrap = hegel_draw_bool (tc) ? 1 : 0;
  int          enc_wbits = hegel_draw_int (tc, 8, 15);
  zt_stream    s;
  zt_inflater  z;
  uint8_t     *in, *out_base, *out;
  size_t       out_size, produced;
  int          delta, rc;
  char         note[96];

  zt_gen_stream (tc, &s, wrap, enc_wbits, 4, &sh, 16u * 1024u);
  delta = hegel_draw_bool (tc) ? hegel_draw_int (tc, -3, 3) : hegel_draw_int (tc, -300, 300);
  if (delta < 0 && (size_t) -delta > s.plain_len)
    out_size = 0;
  else
    out_size = (size_t) ((long) s.plain_len + delta);
  zt_note_stream (tc, &s, wrap ? MAX_WBITS : -MAX_WBITS);
  snprintf (note, sizeof (note), "output buffer of %zu bytes for %zu", out_size, s.plain_len);
  hegel_note (tc, note);

  in = zt_exact_copy (s.comp, s.comp_len);
  out_base = zt_malloc (out_size);
  /* the buffer's end is the allocation's end, also when out_size is 0 */
  out = out_base + ((out_size != 0 ? out_size : 1) - out_size);

  zt_inflater_init (&z, wrap ? MAX_WBITS : -MAX_WBITS, 0xA5);
  z.strm.next_in = in;
  z.strm.avail_in = s.comp_len;
  z.strm.next_out = out;
  z.strm.avail_out = out_size;
  rc = zlib_inflate (&z.strm, Z_FINISH);

  HEGEL_ASSERT (z.strm.avail_out <= out_size, "avail_out grew from %zu to %lu",
                out_size, z.strm.avail_out);
  produced = out_size - (size_t) z.strm.avail_out;
  HEGEL_ASSERT_EQ (z.strm.total_out, produced);
  if (out_size >= s.plain_len) {
    HEGEL_ASSERT (rc == Z_STREAM_END, "buffer large enough (%zu for %zu) but inflate returned %d (%s)",
                  out_size, s.plain_len, rc, z.strm.msg != NULL ? z.strm.msg : "no msg");
    HEGEL_ASSERT_EQ (produced, s.plain_len);
    HEGEL_ASSERT_BYTES_EQ (out, s.plain, s.plain_len);
    HEGEL_ASSERT_EQ (z.strm.avail_in, 0, "input left after Z_STREAM_END");
    HEGEL_ASSERT_EQ (z.strm.total_in, s.comp_len);
  } else {
    HEGEL_ASSERT (rc == Z_BUF_ERROR, "buffer too small (%zu for %zu) but inflate returned %d (%s)",
                  out_size, s.plain_len, rc, z.strm.msg != NULL ? z.strm.msg : "no msg");
    HEGEL_ASSERT_EQ (z.strm.avail_out, 0, "space left in a buffer that is too small");
    HEGEL_ASSERT_BYTES_EQ (out, s.plain, out_size);
  }

  zt_inflater_free (&z);
  free (out_base);
  free (in);
}

int main (void)
{
  hegel_run_test_n (prop_exact_output, 1500);
  return 0;
}
