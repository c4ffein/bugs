/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ubifs/scan.c  ubifs_scan_a_node(), the padding node branch
**            (scan.c:82-110)
** Property:  for a padding node with a good checksum and ANY pad_len field,
**            ubifs_scan_a_node returns
**              28 + pad_len             if pad_len >= 0 as a signed 32-bit
**                                       value, offs + 28 + pad_len <=
**                                       leb_size and 28 + pad_len is a
**                                       multiple of 8 (all computed here in
**                                       64 bits),
**              SCANNED_A_BAD_PAD_NODE   otherwise;
**            in particular the result is never a positive count larger than
**            the room left in the LEB, and never a negative value that is
**            not one of the SCANNED_* codes.
** Contract:  scan.c:87 "Validate the padding node" and scan.c:98 "Make the
**            node pads to 8-byte boundary"; ubifs.h:198-208 lists every
**            return value ("Greater than zero means: 'scanned that number
**            of padding bytes'", SCANNED_A_BAD_PAD_NODE: "a padding node
**            with invalid pad length").  ubifs_scan (scan.c:275-281) and
**            ubifs_recover_leb (recovery.c:660-664) add a positive return
**            value to the offset and the buffer pointer without a further
**            check; any other negative value makes ubifs_scan return
**            -EINVAL where the caller expects -EUCLEAN to start recovery
**            (replay.c).
** Inputs:    pad_len is an on-flash field: the medium is not trusted to be
**            sane (io.c:225-229 says so for node lengths), and the checksum
**            is not a secret.  Drawn on purpose around 0, around the room
**            left, just below INT_MAX, at and above 2^31, and anywhere.
**            offs 8-byte aligned; the buffer is the rest of the LEB,
**            exactly sized.
** Would catch: a bound computed in 32-bit signed arithmetic that wraps for
**            pad_len near INT_MAX (the sum offs + node_len + pad_len at
**            scan.c:89 is an int); an off-by-one at the LEB end; a missing
**            sign check.
** Artifact risk: none known.  The build uses -fwrapv as the kernel does, so
**            the wrapped sum is defined behaviour and the test observes the
**            returned value, not a sanitizer report. */
#include "common.h"

static void test_pad_node_bounds (hegel_testcase *tc)
{
  struct hunt_env *  e = hunt_env_new (tc, false);
  struct ubifs_info *c = &e->c;
  int                quiet = hegel_draw_bool (tc);
  int                offs, room, ret;
  uint32_t           pad_len;
  int64_t            total;
  bool               valid;
  uint8_t *          buf;
  char               note[200];

  /* room for the 28-byte padding node itself */
  offs = 8 * hegel_draw_int (tc, 0, c->leb_size / 8 - 4);
  room = c->leb_size - offs;    /* >= 32 */

  switch (hegel_draw_int (tc, 0, 4)) {
  case 0:
    pad_len = (uint32_t) hegel_draw_int (tc, 0, 64);
    break;
  case 1: {                     /* around what is left after the node */
    int64_t v = (int64_t) room - 28 + hegel_draw_int (tc, -16, 16);

    pad_len = (uint32_t) (v < 0 ? 0 : v);
    break;
  }
  case 2:                       /* just below INT_MAX */
    pad_len = (uint32_t) INT_MAX - (uint32_t) hegel_draw_int (tc, 0, offs + 64);
    break;
  case 3:                       /* negative as a signed 32-bit value */
    pad_len = hegel_draw_bool (tc) ? 0x80000000u + (uint32_t) hegel_draw_int (tc, 0, 64)
                                   : 0xFFFFFFFFu - (uint32_t) hegel_draw_int (tc, 0, 64);
    break;
  default:
    pad_len = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
    break;
  }

  total = 28 + (int64_t) pad_len;
  valid = pad_len <= (uint32_t) INT_MAX && (int64_t) offs + total <= c->leb_size
          && total % 8 == 0;

  snprintf (note, sizeof (note),
            "leb_size %d, offs %d (room %d), pad_len %u (%#x), node + padding = %lld, quiet %d",
            c->leb_size, offs, room, pad_len, pad_len, (long long) total, quiet);
  hegel_note (tc, note);

  buf = malloc ((size_t) room);
  if (!buf)
    abort ();
  memset (buf, 0xFF, (size_t) room);
  ubifs_pad (c, buf, 28);       /* a padding node, pad_len 0 */
  hunt_put_le32 (buf + 24, pad_len);
  ubifs_crc_node (buf, 28);

  ret = ubifs_scan_a_node (c, buf, room, e->lnum, offs, quiet);
  if (valid)
    HEGEL_ASSERT_EQ (ret, total, "a padding node that fits and is aligned");
  else
    HEGEL_ASSERT_EQ (ret, (int) SCANNED_A_BAD_PAD_NODE,
                     "pad_len %u at offs %d: node + padding = %lld, LEB room %d", pad_len,
                     offs, (long long) total, room);
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_pad_node_bounds, 3000);
  return 0;
}
