/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflate (strm, Z_PACKET_FLUSH),
**            zlib_inflateSyncPacket(), zlib_inflateIncomp(),
**            zlib_updatewindow(): the kernel's own additions to zlib 1.2.3
** Property:  a PPP-Deflate session: one raw deflate history shared by all
**            packets.  A compressed packet is one or more non-final blocks
**            followed by the 3-bit header of an empty stored block, padded
**            to a byte (its 00 00 FF FF is not sent); an incompressible
**            packet is handed to zlib_inflateIncomp() as is.  Then, for
**            every packet in order:
**              - a compressed packet inflates, in the call pattern of
**                z_decompress(), to exactly its plaintext, every call
**                returning Z_OK, all its input consumed;
**              - zlib_inflateIncomp() returns Z_OK and consumes its input;
**              - later packets may copy from anything sent before, through
**                either path, up to 2^w_size bytes back;
**              - total_out counts both kinds of packet
** Contract:  include/linux/zlib.h:42-50 ("Z_PACKET_FLUSH ... checks there is
**            no more input data available and the next data is a STORED
**            block.  It also resets the mode to be read for the next data";
**            "zlib_inflateIncomp which copies incompressible data into the
**            history window and adjusts the accounting") and :571-577;
**            inflate.c:153-164 and :777-784; the only caller,
**            drivers/net/ppp/ppp_deflate.c:409-506 (z_decompress: first call
**            with avail_out = 1, then the rest of the buffer, then one
**            overflow byte; anything but Z_OK is DECOMP_FATALERROR) and
**            :515-557 (z_incomp)
** Inputs:    w_size 9..15 (DEFLATE_MIN_SIZE..DEFLATE_MAX_SIZE, the range
**            z_decomp_alloc accepts), windowBits = -w_size; 1..6 packets;
**            compressed packets of 1..3 drawn blocks; incompressible packets
**            of 1..48 drawn bytes or a pattern up to the window size + 300
**            (longer than the window: the "copy >= wsize" branch of
**            zlib_updatewindow); the output buffer is the packet's size plus
**            0..2 bytes, so the exact-fit path with the overflow byte runs
** Would catch: zlib_inflateIncomp() putting the bytes at the wrong place in
**            the window or miscounting whave / write when the data wraps or
**            exceeds the window (later matches then copy wrong bytes);
**            zlib_inflateSyncPacket() refusing a well-formed packet whose
**            data ends exactly at the end of the output buffer, or when the
**            stored-block header straddles a byte; a packet's trailing bits
**            leaking into the next packet's first code
** Artifact risk: the packet framing is written by this test, not by the
**            kernel's deflate (not compiled here).  It follows what
**            zlib_deflate() emits for Z_PACKET_FLUSH: lib/zlib_deflate/
**            deflate.c:428-431 ("Output just the 3-bit `stored' block type
**            value, but not a zero length") and zlib_tr_stored_type_only(),
**            deftree.c:754-761 (send_bits (STORED_BLOCK << 1, 3), then
**            bi_windup).  strm->adler is not checked: in raw mode
**            state->check is never initialised, so zlib_inflateIncomp()
**            computes it from workspace garbage (noted in the wiki). */

#include "common.h"

#define ZT_PPP_MAX_PACKETS  6
#define ZT_PPP_PLAIN_CAP    ((size_t) 256 * 1024)

static void prop_ppp_packets (hegel_testcase *tc)
{
  const zt_shape sh = { .max_syms = 16, .max_rep = 6, .stored_max = 200 };
  int          w_size = hegel_draw_int (tc, 9, 15);
  int          npkt = hegel_draw_int (tc, 1, ZT_PPP_MAX_PACKETS);
  int          fill = hegel_draw_int (tc, 0, 255);
  zt_gen       g;
  zt_inflater  z;
  size_t       wire_total = 0;
  int          p;
  char         note[128];

  zt_gen_init (tc, &g, ZT_PPP_PLAIN_CAP, 3 * ZT_PPP_MAX_PACKETS, w_size);
  zt_inflater_init (&z, -w_size, fill);

  for (p = 0; p < npkt; p++) {
    size_t plain0 = g.plain_len;

    if (hegel_draw_bool (tc)) {
      /* ---- incompressible packet: z_incomp() ---- */
      size_t   room = g.plain_cap - g.plain_len, n, i;
      uint8_t *dst = g.plain + plain0;
      uint8_t *pkt;
      int      rc;

      if (hegel_draw_bool (tc)) {
        unsigned seed = (unsigned) hegel_draw_int (tc, 0, 255);
        unsigned step = (unsigned) hegel_draw_int (tc, 1, 7);

        n = (size_t) hegel_draw_int (tc, 1, (1 << w_size) + 300);
        if (n > room)
          n = room;
        for (i = 0; i < n; i++)
          dst[i] = (uint8_t) (seed + i * step);
      } else {
        uint8_t tmp[48];
        int     got = hegel_draw_bytes (tc, 1, 48, tmp, 48);

        n = (size_t) got;
        if (n > room)
          n = room;
        for (i = 0; i < n; i++)
          dst[i] = tmp[i];
      }
      if (n == 0)
        continue;
      snprintf (note, sizeof (note), "packet %d: incompressible, %zu bytes (history %zu)",
                p, n, plain0);
      hegel_note (tc, note);

      pkt = zt_exact_copy (dst, n);
      z.strm.next_in = pkt;
      z.strm.avail_in = n;
      rc = zlib_inflateIncomp (&z.strm);
      HEGEL_ASSERT (rc == Z_OK, "packet %d: zlib_inflateIncomp returned %d", p, rc);
      HEGEL_ASSERT_EQ (z.strm.avail_in, 0, "packet %d: input left by zlib_inflateIncomp", p);
      free (pkt);
      g.plain_len += n;
      wire_total += n;
    } else {
      /* ---- compressed packet: z_decompress() ---- */
      size_t   byte0 = g.w.nbits >> 3, pkt_len, plen, cap, given, produced;
      int      nb = hegel_draw_int (tc, 1, 3), b, calls = 0, overflow = 0;
      int      slack = hegel_draw_int (tc, 0, 2);
      int      one_first = hegel_draw_bool (tc) ? 1 : 0;
      uint8_t *pkt, *out_base, *out;
      uint8_t  overflow_buf[1];

      HEGEL_ASSERT ((g.w.nbits & 7) == 0, "test bug: packet does not start on a byte");
      for (b = 0; b < nb; b++)
        zt_gen_block (tc, &g, &sh, 0);
      zt_bw_bits (&g.w, 0, 3);          /* not final, type "stored" */
      zt_bw_align (&g.w);               /* ... and its LEN / NLEN are not sent */
      pkt_len = (g.w.nbits >> 3) - byte0;
      plen = g.plain_len - plain0;
      snprintf (note, sizeof (note),
                "packet %d: compressed, %zu bytes -> %zu bytes (history %zu), buffer +%d, %s",
                p, pkt_len, plen, plain0, slack, one_first ? "1 byte first" : "whole buffer");
      hegel_note (tc, note);

      pkt = zt_exact_copy (g.w.buf + byte0, pkt_len);
      cap = plen + (size_t) slack;
      out_base = zt_malloc (cap);
      out = out_base + ((cap != 0 ? cap : 1) - cap);

      z.strm.next_in = pkt;
      z.strm.avail_in = pkt_len;
      given = one_first && cap > 1 ? 1 : cap;
      z.strm.next_out = out;
      z.strm.avail_out = given;
      for (;;) {
        int rc = zlib_inflate (&z.strm, Z_PACKET_FLUSH);

        calls++;
        HEGEL_ASSERT (rc == Z_OK,
                      "packet %d: inflate (Z_PACKET_FLUSH) returned %d (%s) on call %d, "
                      "avail_in %lu, avail_out %lu",
                      p, rc, z.strm.msg != NULL ? z.strm.msg : "no msg", calls,
                      z.strm.avail_in, z.strm.avail_out);
        if (z.strm.avail_out != 0)
          break;                        /* z_decompress: "all done" */
        if (given < cap) {
          z.strm.avail_out = cap - given;       /* next_out is already there */
          given = cap;
        } else {
          HEGEL_ASSERT (!overflow, "packet %d: inflate wants more than %zu + 1 bytes of output",
                        p, cap);
          z.strm.next_out = overflow_buf;
          z.strm.avail_out = 1;
          overflow = 1;
        }
        HEGEL_ASSERT (calls < 8, "packet %d: z_decompress loop does not end", p);
      }
      produced = overflow ? cap + 1 - (size_t) z.strm.avail_out
                          : given - (size_t) z.strm.avail_out;
      HEGEL_ASSERT_EQ (produced, plen, "packet %d: bytes produced", p);
      HEGEL_ASSERT_BYTES_EQ (out, g.plain + plain0, plen, "packet %d", p);
      HEGEL_ASSERT_EQ (z.strm.avail_in, 0, "packet %d: input left", p);
      free (out_base);
      free (pkt);
      wire_total += pkt_len;
    }
    HEGEL_ASSERT_EQ (z.strm.total_out, g.plain_len, "total_out after packet %d", p);
    HEGEL_ASSERT_EQ (z.strm.total_in, wire_total, "total_in after packet %d", p);
  }

  zt_inflater_free (&z);
}

int main (void)
{
  hegel_run_test_n (prop_ppp_packets, 1000);
  return 0;
}
