/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflate (strm, Z_BLOCK) and the
**            strm->data_type it leaves (inflate.c:409, :757-758); the bit
**            accounting of inflate_fast()'s return (inffast.c:310-314)
** Property:  with the whole stream available, Z_BLOCK stops once after the
**            zlib header (zlib streams only) and once after every deflate
**            block, and nowhere else unless the output chunk is full.  At
**            the stop after block i: total_out is the output of blocks
**            0..i, total_in is the number of bytes holding the stream up to
**            the block's last bit, data_type is 128 + (64 if block i is the
**            final block) + the number of bits of that last byte that
**            belong to what follows.  The call after the last stop returns
**            Z_STREAM_END with data_type 64 and the output complete
** Contract:  include/linux/zlib.h:372-391 ("Z_BLOCK requests that inflate()
**            stop if and when it gets to the next deflate block boundary.
**            When decoding the zlib or gzip format, this will cause
**            inflate() to return immediately after the header and before
**            the first block.  When doing a raw inflate, inflate() will go
**            ahead and process the first block"; "set strm->data_type to
**            the number of unused bits in the last byte taken from
**            strm->next_in, plus 64 if inflate() is currently decoding the
**            last block in the deflate stream, plus 128 if inflate()
**            returned immediately after decoding an end-of-block code or
**            decoding the complete header"; "the number of unused bits ...
**            will be less than eight" when bit 7 is set)
** Inputs:    a generated valid stream of 1..6 blocks (the generator records
**            the bit position and the output size at each block end), raw or
**            zlib-wrapped, windowBits 15; output either one buffer for
**            everything or chunks of 1..300 bytes (below 258: the fast path
**            never runs; above: it does)
** Would catch: inflate_fast() returning a whole unused byte too many or too
**            few (total_in and the unused-bit count both shift); a block
**            boundary missed because the end-of-block code was decoded by
**            the fast path; bit 6 set one block early or late; a stored
**            block reported with leftover bits; the header stop missing
** Artifact risk: no kernel caller passes Z_BLOCK today (grep: none), so a
**            failure here is a broken documented interface, not a failure
**            of an existing user.  The expected total_in assumes inflate
**            takes input a byte at a time and gives back every whole byte it
**            did not use, which is what the comment at inffast.c:310 and the
**            "less than eight" sentence of zlib.h promise. */

#include "common.h"

static void prop_block_stops (hegel_testcase *tc)
{
  const zt_shape sh = { .max_syms = 24, .max_rep = 8, .stored_max = 400 };
  int          wrap = hegel_draw_bool (tc) ? 1 : 0;
  int          out_k = hegel_draw_bool (tc) ? hegel_draw_int (tc, 1, 300) : 0;
  zt_stream    s;
  zt_inflater  z;
  uint8_t     *in, *acc, *scratch;
  size_t       acc_cap, got = 0, budget, calls;
  int          nstops, stop = 0, rc = Z_OK;

  zt_gen_stream (tc, &s, wrap, hegel_draw_int (tc, 8, 15), 6, &sh, 12u * 1024u);
  zt_note_stream (tc, &s, wrap ? MAX_WBITS : -MAX_WBITS);
  nstops = s.nblocks + (wrap ? 1 : 0);

  in = zt_exact_copy (s.comp, s.comp_len);
  acc_cap = s.plain_len + 1;            /* one spare byte: output must not grow */
  acc = zt_malloc (acc_cap);
  scratch = zt_malloc (300);
  memset (scratch, 0xEE, 300);

  zt_inflater_init (&z, wrap ? MAX_WBITS : -MAX_WBITS, 0x5A);
  z.strm.next_in = in;
  z.strm.avail_in = s.comp_len;
  z.strm.next_out = acc;
  z.strm.avail_out = acc_cap;
  budget = s.comp_len + s.plain_len + (size_t) nstops + 16;

  for (calls = 0; calls < budget; calls++) {
    size_t   oc = 0;
    uint8_t *chunk = NULL;

    HEGEL_ASSERT (got <= s.plain_len, "more output (%zu bytes) than the stream holds (%zu)",
                  got, s.plain_len);
    if (out_k != 0) {
      oc = acc_cap - got;
      if (oc > (size_t) out_k)
        oc = (size_t) out_k;
      chunk = scratch + (300 - oc);
      z.strm.next_out = chunk;
      z.strm.avail_out = oc;
    }
    rc = zlib_inflate (&z.strm, Z_BLOCK);
    if (out_k != 0) {
      size_t n;

      HEGEL_ASSERT (z.strm.avail_out <= oc, "avail_out grew from %zu to %lu", oc, z.strm.avail_out);
      n = oc - (size_t) z.strm.avail_out;
      memcpy (acc + got, chunk, n);
      memset (chunk, 0xEE, n);
      got += n;
    } else {
      HEGEL_ASSERT (z.strm.avail_out <= acc_cap, "avail_out grew to %lu", z.strm.avail_out);
      got = acc_cap - (size_t) z.strm.avail_out;
    }
    if (rc == Z_STREAM_END)
      break;
    HEGEL_ASSERT (rc == Z_OK, "inflate (Z_BLOCK) returned %d (%s) after %d of %d stops", rc,
                  z.strm.msg != NULL ? z.strm.msg : "no msg", stop, nstops);

    if (z.strm.data_type & 128) {
      size_t exp_in, exp_out;
      int    exp_type;

      HEGEL_ASSERT (stop < nstops, "stop %d reported, the stream has %d block boundaries",
                    stop + 1, nstops);
      if (wrap && stop == 0) {
        exp_in = 2;
        exp_out = 0;
        exp_type = 128;
      } else {
        int    b = stop - (wrap ? 1 : 0);
        size_t bit = s.blk_end_bit[b];

        exp_in = (bit + 7) / 8;
        exp_out = s.blk_end_out[b];
        exp_type = 128 + (b == s.nblocks - 1 ? 64 : 0) + (int) ((8 - bit % 8) % 8);
      }
      HEGEL_ASSERT_EQ (z.strm.total_out, exp_out, "total_out at stop %d of %d", stop + 1, nstops);
      HEGEL_ASSERT_EQ (z.strm.total_in, exp_in, "total_in at stop %d of %d", stop + 1, nstops);
      HEGEL_ASSERT_EQ (z.strm.data_type, exp_type, "data_type at stop %d of %d", stop + 1, nstops);
      stop++;
    } else {
      HEGEL_ASSERT (out_k != 0 && z.strm.avail_out == 0,
                    "Z_OK away from a block boundary (data_type %d) with %lu bytes of input and "
                    "%lu bytes of output space left, after %d of %d stops",
                    z.strm.data_type, z.strm.avail_in, z.strm.avail_out, stop, nstops);
    }
  }

  HEGEL_ASSERT (rc == Z_STREAM_END, "no Z_STREAM_END after %zu calls (last return %d)", calls, rc);
  HEGEL_ASSERT_EQ (stop, nstops, "block-boundary stops before Z_STREAM_END");
  HEGEL_ASSERT_EQ (z.strm.data_type, 64, "data_type at Z_STREAM_END");
  HEGEL_ASSERT_EQ (z.strm.total_in, s.comp_len);
  HEGEL_ASSERT_EQ (got, s.plain_len, "bytes produced");
  HEGEL_ASSERT_BYTES_EQ (acc, s.plain, s.plain_len);

  zt_inflater_free (&z);
  free (scratch);
  free (acc);
  free (in);
}

int main (void)
{
  hegel_run_test_n (prop_block_stops, 1500);
  return 0;
}
