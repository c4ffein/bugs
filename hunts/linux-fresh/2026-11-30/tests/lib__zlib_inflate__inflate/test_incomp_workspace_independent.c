/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    lib/zlib_inflate/inflate.c  zlib_inflateIncomp() (inflate.c:
**            785-814) on a raw stream, as drivers/net/ppp/ppp_deflate.c
**            uses it; zlib_inflateInit2() / zlib_inflateReset(), which are
**            what should have initialised everything it reads
** Property:  what a caller can observe after zlib_inflateIncomp() does not
**            depend on what the workspace memory contained before
**            zlib_inflateInit2(): two streams set up identically except for
**            the byte the workspace was filled with, given the same
**            incompressible packets, end with the same return values,
**            total_in, total_out, avail_in and strm->adler
** Contract:  include/linux/zlib.h:315-319 (the workspace is plain memory of
**            zlib_inflate_workspacesize() bytes; nothing asks the caller to
**            clear it) and :561-565 (reset is "equivalent to inflateEnd
**            followed by inflateInit": a defined starting state);
**            drivers/net/ppp/ppp_deflate.c:321 allocates it with vmalloc(),
**            i.e. uninitialised, and :325 opens a raw stream;
**            inflate.c:782-783 says of zlib_inflateIncomp(): "the checksum
**            will have been updated if need be"
** Inputs:    w_size 9..15, windowBits = -w_size (PPP's); 1..4 packets of
**            1..48 drawn bytes; two different drawn fill bytes
** Would catch: a field read before anything wrote it.  By reading there is
**            one: on a raw stream nothing sets state->check (zlib_inflateInit2
**            and zlib_inflateReset do not touch it, and inflate's HEAD state
**            only does for wrapped streams), yet zlib_inflateIncomp() runs
**            zlib_adler32 (state->check, ...) unconditionally (inflate.c:804)
**            and stores the result in strm->adler, where zlib_inflate()
**            itself is guarded by state->wrap (inflate.c:753).  Expected RED
**            on strm->adler if that reading is right
** Artifact risk: strm->adler has no documented meaning on a raw stream
**            ("not generating a check value", zlib.h:537), and PPP never
**            reads it: the finding is an uninitialised read plus an Adler-32
**            computed over every incompressible packet for nothing, not a
**            wrong result on the wire.  If triage decides that is not worth
**            a patch, drop the adler comparison and keep the rest. */

#include "common.h"

static void prop_incomp_workspace_independent (hegel_testcase *tc)
{
  int          w_size = hegel_draw_int (tc, 9, 15);
  int          npkt = hegel_draw_int (tc, 1, 4);
  int          fill_a = hegel_draw_int (tc, 0, 255);
  int          fill_b = (fill_a + 1 + hegel_draw_int (tc, 0, 254)) % 256;
  zt_inflater  za, zb;
  int          p;
  char         note[96];

  snprintf (note, sizeof (note), "windowBits %d, workspace filled with 0x%02x and 0x%02x",
            -w_size, fill_a, fill_b);
  hegel_note (tc, note);
  zt_inflater_init (&za, -w_size, fill_a);
  zt_inflater_init (&zb, -w_size, fill_b);
  HEGEL_ASSERT_EQ (za.strm.adler, zb.strm.adler, "strm->adler after zlib_inflateInit2");

  for (p = 0; p < npkt; p++) {
    uint8_t  tmp[48];
    int      n = hegel_draw_bytes (tc, 1, 48, tmp, 48);
    uint8_t *pkt_a = zt_exact_copy (tmp, (size_t) n);
    uint8_t *pkt_b = zt_exact_copy (tmp, (size_t) n);
    int      rc_a, rc_b;

    za.strm.next_in = pkt_a;
    za.strm.avail_in = (unsigned long) n;
    zb.strm.next_in = pkt_b;
    zb.strm.avail_in = (unsigned long) n;
    rc_a = zlib_inflateIncomp (&za.strm);
    rc_b = zlib_inflateIncomp (&zb.strm);

    HEGEL_ASSERT (rc_a == Z_OK && rc_b == Z_OK, "packet %d: zlib_inflateIncomp returned %d and %d",
                  p, rc_a, rc_b);
    HEGEL_ASSERT_EQ (za.strm.avail_in, zb.strm.avail_in, "avail_in after packet %d", p);
    HEGEL_ASSERT_EQ (za.strm.total_in, zb.strm.total_in, "total_in after packet %d", p);
    HEGEL_ASSERT_EQ (za.strm.total_out, zb.strm.total_out, "total_out after packet %d", p);
    HEGEL_ASSERT_EQ (za.strm.adler, zb.strm.adler,
                     "strm->adler after packet %d differs with the workspace's old contents "
                     "(0x%02x against 0x%02x)", p, fill_a, fill_b);
    free (pkt_a);
    free (pkt_b);
  }

  zt_inflater_free (&za);
  zt_inflater_free (&zb);
}

int main (void)
{
  hegel_run_test_n (prop_incomp_workspace_independent, 300);
  return 0;
}
