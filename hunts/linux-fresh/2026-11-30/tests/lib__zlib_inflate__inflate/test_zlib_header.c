/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflate(): the HEAD, DICTID,
**            DICT and CHECK states (inflate.c:365-407, :704-723), i.e. the
**            zlib wrapper around the deflate data
** Property:  for a 2-byte header CMF, FLG followed by one stored block of
**            data and a 4-byte trailer, inflate's verdict is the one RFC
**            1950 and zlib.h give:
**              - (CMF * 256 + FLG) % 31 != 0, or method (CMF & 15) != 8, or
**                a window of 2^((CMF >> 4) + 8) larger than the 2^windowBits
**                the stream was opened with: Z_DATA_ERROR, no output;
**              - else, FDICT (FLG bit 5) set: Z_NEED_DICT, strm->adler = the
**                next four bytes read big-endian (the dictionary id), six
**                bytes consumed, no output;
**              - else the data comes out, and the result is Z_STREAM_END
**                with strm->adler = Adler-32 of the data when the trailer is
**                that Adler-32 (big-endian), Z_DATA_ERROR when it is not;
**            whatever the chunking of the input and output
** Contract:  include/linux/zlib.h:410-417 ("inflate sets strm->adler to the
**            adler32 checksum of the dictionary chosen by the compressor and
**            returns Z_NEED_DICT"; "At the end of the stream, inflate()
**            checks that its computed adler32 checksum is equal to that
**            saved by the compressor and returns Z_STREAM_END only if the
**            checksum is correct") and :531-533 ("If a compressed stream
**            with a larger window size is given as input, inflate() will
**            return with the error code Z_DATA_ERROR"); zlib.h:27-29 names
**            RFC 1950 as the format.  fs/jffs2/compr_zlib.c:160-162 and
**            fs/btrfs/zlib.c:369-371 re-implement the same three header
**            tests before choosing windowBits
** Inputs:    on-disk bytes (cramfs, squashfs, isofs, zram all hand whole
**            zlib streams to inflate).  Header: either two arbitrary bytes,
**            or a valid one built from drawn CINFO 0..7, FLEVEL, FDICT;
**            windowBits 8..15; 0..16 data bytes; trailer correct or four
**            drawn bytes; input and output chunked by the shared driver
** Would catch: the window test off by one (CINFO + 8 == windowBits must be
**            accepted, + 9 refused); FDICT read from the wrong bit after the
**            4-bit drop; the dictionary id or the trailer assembled in the
**            wrong byte order, or from a `hold` that still has stale bits
**            when the bytes arrive one at a time; a wrong checksum accepted
** Artifact risk: none known.  Only return codes, byte counts and adler are
**            compared, not the text of strm->msg.  total_in is not checked
**            on the Z_NEED_DICT path: the DICT state returns without going
**            through inf_leave, as upstream zlib 1.2.3 does (noted in the
**            wiki, not asserted). */

#include "common.h"

static void prop_zlib_header (hegel_testcase *tc)
{
  int          wbits = hegel_draw_int (tc, 8, 15);
  unsigned     cmf, flg;
  uint8_t      data[16], stream[2 + 5 + 16 + 4], trailer[4], acc[16 + 8];
  int          ndata, i, expect, good_trailer;
  size_t       len = 0;
  uint32_t     sum, dictid;
  zt_chunking  ck;
  zt_inflater  z;
  zt_run       r;
  uint8_t     *in;
  char         note[120];

  if (hegel_draw_bool (tc)) {
    cmf = (unsigned) hegel_draw_int (tc, 0, 255);
    flg = (unsigned) hegel_draw_int (tc, 0, 255);
  } else {
    unsigned cinfo = (unsigned) hegel_draw_int (tc, 0, 7);
    unsigned flevel = (unsigned) hegel_draw_int (tc, 0, 3);
    unsigned fdict = hegel_draw_bool (tc) ? 1u : 0u;
    unsigned rem;

    cmf = (cinfo << 4) | 8u;
    flg = (flevel << 6) | (fdict << 5);
    rem = (cmf * 256u + flg) % 31u;
    if (rem != 0)
      flg += 31u - rem;         /* FCHECK: at most 30, stays in the low 5 bits */
  }
  ndata = hegel_draw_bytes (tc, 0, 16, data, 16);
  sum = zt_adler32 (data, (size_t) ndata);
  trailer[0] = (uint8_t) (sum >> 24);
  trailer[1] = (uint8_t) (sum >> 16);
  trailer[2] = (uint8_t) (sum >> 8);
  trailer[3] = (uint8_t) sum;
  if (hegel_draw_bool (tc))
    for (i = 0; i < 4; i++)
      trailer[i] = (uint8_t) hegel_draw_int (tc, 0, 255);
  good_trailer = trailer[0] == (uint8_t) (sum >> 24) && trailer[1] == (uint8_t) (sum >> 16)
                 && trailer[2] == (uint8_t) (sum >> 8) && trailer[3] == (uint8_t) sum;
  ck = zt_draw_chunking (tc);

  stream[len++] = (uint8_t) cmf;
  stream[len++] = (uint8_t) flg;
  stream[len++] = 0x01;                         /* final block, stored */
  stream[len++] = (uint8_t) ndata;              /* LEN, little-endian */
  stream[len++] = 0x00;
  stream[len++] = (uint8_t) ~ndata;             /* NLEN */
  stream[len++] = 0xFF;
  for (i = 0; i < ndata; i++)
    stream[len++] = data[i];
  for (i = 0; i < 4; i++)
    stream[len++] = trailer[i];
  dictid = ((uint32_t) stream[2] << 24) | ((uint32_t) stream[3] << 16)
           | ((uint32_t) stream[4] << 8) | (uint32_t) stream[5];

  /* The verdict, from RFC 1950 2.2 and zlib.h. */
  if ((cmf * 256u + flg) % 31u != 0 || (cmf & 15u) != 8u || (cmf >> 4) + 8u > (unsigned) wbits)
    expect = Z_DATA_ERROR;
  else if (flg & 0x20u)
    expect = Z_NEED_DICT;
  else
    expect = good_trailer ? Z_STREAM_END : Z_DATA_ERROR;

  snprintf (note, sizeof (note),
            "CMF 0x%02x FLG 0x%02x windowBits %d, %d data bytes, trailer %s: expect %d",
            cmf, flg, wbits, ndata, good_trailer ? "good" : "bad", expect);
  hegel_note (tc, note);

  in = zt_exact_copy (stream, len);
  zt_inflater_init (&z, wbits, 0xC3);
  r = zt_inflate_run (tc, &z.strm, in, len, acc, sizeof (acc), ck, Z_NO_FLUSH);

  HEGEL_ASSERT (r.ret == expect, "inflate returned %d (%s), expected %d", r.ret,
                z.strm.msg != NULL ? z.strm.msg : "no msg", expect);
  if (expect == Z_NEED_DICT) {
    HEGEL_ASSERT_EQ (z.strm.adler, dictid, "strm->adler at Z_NEED_DICT");
    HEGEL_ASSERT_EQ (r.in_used, 6, "bytes consumed at Z_NEED_DICT");
    HEGEL_ASSERT_EQ (r.out_len, 0);
  } else if ((cmf * 256u + flg) % 31u != 0 || (cmf & 15u) != 8u
             || (cmf >> 4) + 8u > (unsigned) wbits) {
    HEGEL_ASSERT_EQ (r.out_len, 0, "output after a refused header");
  } else {
    /* the data is delivered before the trailer is checked */
    HEGEL_ASSERT_EQ (r.out_len, (size_t) ndata);
    HEGEL_ASSERT_BYTES_EQ (acc, data, (size_t) ndata);
    HEGEL_ASSERT_EQ (z.strm.total_out, (size_t) ndata);
    if (expect == Z_STREAM_END) {
      HEGEL_ASSERT_EQ (z.strm.adler, sum, "strm->adler at Z_STREAM_END");
      HEGEL_ASSERT_EQ (r.in_used, len);
      HEGEL_ASSERT_EQ (z.strm.total_in, len);
    }
  }

  zt_inflater_free (&z);
  free (in);
}

int main (void)
{
  hegel_run_test_n (prop_zlib_header, 3000);
  return 0;
}
