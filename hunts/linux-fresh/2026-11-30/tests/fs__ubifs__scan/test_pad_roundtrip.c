/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ubifs/scan.c  ubifs_scan_a_node(), scan_padding_bytes()
**            against fs/ubifs/io.c  ubifs_pad()
** Property:  ubifs_scan_a_node (ubifs_pad (pad)) == pad: whatever number of
**            bytes the writer pads, the scanner skips exactly that many,
**            whether the padding came out as a padding node (pad >= 28) or
**            as padding bytes (pad < 28) — both when the buffer runs on to
**            the LEB end and when it ends right after the padding.
** Contract:  io.c:312-327 kernel-doc of ubifs_pad ("Padding nodes help when
**            the media is being scanned"; padding bytes when a padding node
**            does not fit); ubifs.h:198-208 ("Greater than zero means:
**            'scanned that number of padding bytes'"); scan.c:275-281 adds
**            the return value to the offset.  Callers of ubifs_pad pad a
**            multiple of 8: up to the min. I/O unit (io.c:584, recovery.c)
**            or over a gap (tnc_commit.c).
** Inputs:    offs 8-byte aligned in the LEB; pad a multiple of 8 from 8 to
**            the room left, biased to 8/16/24 (bytes), 32 (the smallest
**            padding node that is a multiple of 8), up to the next min. I/O
**            unit, and the whole room; after the padding either erased
**            space, a node magic, or any byte that is not the padding byte
**            (the format guarantees that: ubifs-media.h, "must not be first
**            or last byte of node magic").
** Would catch: pad_len read as the total instead of the part after the
**            28-byte node; the padding-byte counter running past the
**            buffer or past 24; a wrong LEB-end check that rejects padding
**            that ends exactly at the LEB end.
** Artifact risk: none known; both sides are kernel code. */
#include "common.h"

static void test_pad_roundtrip (hegel_testcase *tc)
{
  struct hunt_env *  e = hunt_env_new (tc, false);
  struct ubifs_info *c = &e->c;
  int                quiet = hegel_draw_bool (tc);
  int                offs, room, pad, ret;
  uint8_t *          buf;
  uint8_t *          tight;
  char               note[160];

  offs = 8 * hegel_draw_int (tc, 0, c->leb_size / 8 - 1);
  room = c->leb_size - offs;    /* >= 8, a multiple of 8 */

  switch (hegel_draw_int (tc, 0, 5)) {
  case 0:
    pad = 8 * hegel_draw_int (tc, 1, 3);
    break;
  case 1:
    pad = 32;
    break;
  case 2:
    pad = ALIGN (offs + 8, c->min_io_size) - offs;
    break;
  case 3:
    pad = room;
    break;
  default:
    pad = 8 * hegel_draw_int (tc, 1, room / 8);
    break;
  }
  if (pad > room)
    pad = room;

  snprintf (note, sizeof (note), "leb_size %d, min_io %d, offs %d, pad %d, quiet %d",
            c->leb_size, c->min_io_size, offs, pad, quiet);
  hegel_note (tc, note);

  /* the rest of the LEB from offs on, exactly as long as it is */
  buf = malloc ((size_t) room);
  if (!buf)
    abort ();
  memset (buf, 0xFF, (size_t) room);
  ubifs_pad (c, buf, pad);
  if (pad < room) {
    switch (hegel_draw_int (tc, 0, 2)) {
    case 0:                     /* erased space follows */
      break;
    case 1:                     /* a node follows */
      hunt_put_le32 (buf + pad, UBIFS_NODE_MAGIC);
      break;
    default: {                  /* anything but the padding byte follows */
      int b = hegel_draw_int (tc, 0, 254);

      buf[pad] = (uint8_t) (b >= UBIFS_PADDING_BYTE ? b + 1 : b);
      break;
    }
    }
  }

  ret = ubifs_scan_a_node (c, buf, room, e->lnum, offs, quiet);
  HEGEL_ASSERT_EQ (ret, pad, "scanning with the whole rest of the LEB (%d bytes)", room);

  /* the same padding in a buffer that ends where the padding ends */
  tight = malloc ((size_t) pad);
  if (!tight)
    abort ();
  memcpy (tight, buf, (size_t) pad);
  ret = ubifs_scan_a_node (c, tight, pad, e->lnum, offs, quiet);
  HEGEL_ASSERT_EQ (ret, pad, "scanning a buffer of exactly the %d padded bytes", pad);

  free (tight);
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_pad_roundtrip, 3000);
  return 0;
}
