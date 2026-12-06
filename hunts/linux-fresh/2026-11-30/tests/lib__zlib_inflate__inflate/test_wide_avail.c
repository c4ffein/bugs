/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflate(): LOAD() / RESTORE()
**            (inflate.c:185-204) between z_stream's avail_in / avail_out,
**            which are uLong (include/linux/zlib.h:86, :90), and the
**            function's `unsigned have, left` (inflate.c:336)
** Property:  avail_in and avail_out mean the same thing above 2^32 as
**            below: given a valid stream of C bytes that decodes to N bytes,
**            avail_in >= C and avail_out >= N, one call returns
**            Z_STREAM_END with the N bytes written, and afterwards
**            avail_in has dropped by exactly C and avail_out by exactly N
** Contract:  include/linux/zlib.h:85-90 ("number of bytes available at
**            next_in", "remaining free space at next_out": both uLong) and
**            :352-361 ("update next_in and avail_in accordingly", "update
**            next_out and avail_out accordingly").  A caller that passes a
**            64-bit value: lib/decompress_inflate.c:58 sets out_len =
**            ((size_t)~0) - (size_t)out_buf ("no limit") when the caller
**            gave no output size, and :131 stores it in avail_out; :113
**            stores a `long` input length in avail_in.  The s390 hardware
**            path keeps the full width (lib/zlib_dfltcc/dfltcc_inflate.c:
**            75-83 uses size_t), the software path here does not
** Inputs:    a small generated stream.  avail_in = in_hi * 2^32 + in_lo and
**            avail_out = out_hi * 2^32 + out_lo with in_hi, out_hi in 0..2.
**            When a high part is 0 the low part is at least what the stream
**            needs (an ordinary call, which must and does pass); when it is
**            not, the low part is anything from 0 up
** Would catch: exactly what reading suggests is there: the value is cut to
**            32 bits on the way in and written back cut, so (a) a count
**            whose low 32 bits are small makes inflate stop early or report
**            Z_BUF_ERROR with gigabytes "available", and (b) after any call
**            the caller's avail_in / avail_out is off by a multiple of 2^32
** Artifact risk: the test cannot own 4 GiB buffers, so a count above 2^32
**            promises more than is allocated, as the "no limit" caller does.
**            Both buffers are sized so that neither a correct nor a
**            truncating inflate leaves them: the input is followed by 16
**            spare zero bytes and in_lo never exceeds C + 16 (the fast path
**            may look a few bytes ahead before giving them back), the
**            output buffer holds N + 300 bytes and out_lo never exceeds
**            that.  Expected RED if the truncation is real; whether the
**            maintainers call it a bug or an undocumented 4 GiB limit of
**            the software path is for triage: see the wiki. */

#include "common.h"

#define ZT_WIDE_PAD  16

static void prop_wide_avail (hegel_testcase *tc)
{
  const zt_shape sh = { .max_syms = 24, .max_rep = 4, .stored_max = 300 };
  int          wrap = hegel_draw_bool (tc) ? 1 : 0;
  zt_stream    s;
  zt_inflater  z;
  uint8_t     *in, *out;
  size_t       in_real, out_real, i;
  unsigned long in_hi, out_hi, in_lo, out_lo, avail_in0, avail_out0;
  int          rc;
  char         note[160];

  zt_gen_stream (tc, &s, wrap, hegel_draw_int (tc, 8, 15), 3, &sh, 4096);
  in_real = s.comp_len + ZT_WIDE_PAD;
  out_real = s.plain_len + 300;

  in_hi = (unsigned long) hegel_draw_int (tc, 0, 2);
  in_lo = in_hi != 0 ? hegel_draw_usize (tc, 0, in_real)
                     : s.comp_len + hegel_draw_usize (tc, 0, ZT_WIDE_PAD);
  out_hi = (unsigned long) hegel_draw_int (tc, 0, 2);
  out_lo = out_hi != 0 ? hegel_draw_usize (tc, 0, out_real)
                       : s.plain_len + hegel_draw_usize (tc, 0, 300);
  avail_in0 = (in_hi << 32) + in_lo;
  avail_out0 = (out_hi << 32) + out_lo;
  zt_note_stream (tc, &s, wrap ? MAX_WBITS : -MAX_WBITS);
  snprintf (note, sizeof (note), "avail_in 0x%lx (stream is %zu bytes), avail_out 0x%lx (output is %zu bytes)",
            avail_in0, s.comp_len, avail_out0, s.plain_len);
  hegel_note (tc, note);

  in = zt_malloc (in_real);
  for (i = 0; i < s.comp_len; i++)
    in[i] = s.comp[i];
  for (i = s.comp_len; i < in_real; i++)
    in[i] = 0;
  out = zt_malloc (out_real);

  zt_inflater_init (&z, wrap ? MAX_WBITS : -MAX_WBITS, 0x00);
  z.strm.next_in = in;
  z.strm.avail_in = avail_in0;
  z.strm.next_out = out;
  z.strm.avail_out = avail_out0;
  rc = zlib_inflate (&z.strm, Z_NO_FLUSH);

  HEGEL_ASSERT (rc == Z_STREAM_END,
                "avail_in 0x%lx, avail_out 0x%lx: inflate returned %d (%s) with %lu bytes "
                "consumed of %zu and %lu produced of %zu",
                avail_in0, avail_out0, rc, z.strm.msg != NULL ? z.strm.msg : "no msg",
                z.strm.total_in, s.comp_len, z.strm.total_out, s.plain_len);
  HEGEL_ASSERT_EQ (z.strm.total_out, s.plain_len);
  HEGEL_ASSERT_BYTES_EQ (out, s.plain, s.plain_len);
  HEGEL_ASSERT_EQ (z.strm.total_in, s.comp_len);
  HEGEL_ASSERT (z.strm.next_in == in + s.comp_len, "next_in is %td bytes into the input, not %zu",
                z.strm.next_in - in, s.comp_len);
  HEGEL_ASSERT_EQ (avail_in0 - z.strm.avail_in, s.comp_len,
                   "drop of avail_in (0x%lx before, 0x%lx after)", avail_in0, z.strm.avail_in);
  HEGEL_ASSERT_EQ (avail_out0 - z.strm.avail_out, s.plain_len,
                   "drop of avail_out (0x%lx before, 0x%lx after)", avail_out0, z.strm.avail_out);

  zt_inflater_free (&z);
  free (out);
  free (in);
}

int main (void)
{
  hegel_run_test_n (prop_wide_avail, 300);
  return 0;
}
