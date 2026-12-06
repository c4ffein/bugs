/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ubifs/scan.c  ubifs_scan_a_node(), with the length check it
**            relies on, fs/ubifs/io.c  ubifs_check_node() (io.c:272-281)
** Property:  a node header whose length field does not fit between its
**            offset and the LEB end (offs + len > leb_size computed in 64
**            bits, or len negative as a signed 32-bit value) is reported as
**            SCANNED_A_CORRUPT_NODE, and deciding so reads nothing outside
**            the buffer, which is exactly the rest of the LEB (ASan).
**            Checked twice: with the node length table as it is after the
**            superblock was read, and as it is before (run 2: "early").
** Contract:  io.c:225-229, kernel-doc of ubifs_check_node: "This function
**            also validates node length to prevent UBIFS from becoming
**            crazy when an attacker feeds it a file-system image with
**            incorrect nodes. For example, too large node length in the
**            common header could cause UBIFS to read memory outside of
**            allocated buffer when checking the CRC checksum."
**            scan.c:79-80 turns its failure into SCANNED_A_CORRUPT_NODE and
**            scan.c:307 advances by the length it let through.
**            The early table is live during a scan: super.c:1209 sets it
**            (index node maximum INT_MAX, "amended later when superblock is
**            read"), super.c:1288 ubifs_read_superblock ->
**            ubifs_sb_verify_signature -> auth.c:198 ubifs_scan (c,
**            UBIFS_SB_LNUM, UBIFS_SB_NODE_SZ, ...) runs on an authenticated
**            image, and only super.c:1305 init_constants_sb amends it.
** Inputs:    the header is on-flash data.  Node type: any of the 14, or an
**            unknown one; length field drawn on purpose just past the room
**            left, just below INT_MAX, negative as int, or anywhere, and
**            never one that fits.  The checksum field is arbitrary (no
**            checksum of bytes that are not there can be right).  offs
**            8-byte aligned.
** Would catch: `node_len + offs > c->leb_size` evaluated in int, which
**            wraps for node_len near INT_MAX when offs > 0 and then only
**            the per-type maximum stands between the header and a checksum
**            over node_len bytes; a missing sign check on the length.
** Artifact risk: the early table is restated in shim/ubifs_shim.h from
**            super.c:585-617.  A red in run 2 only (early) and a green run
**            1 point at the INT_MAX maximum of that table; whether the
**            signature scan can meet such a header is a question about
**            auth.c's call site, not about the shim. */
#include "common.h"

static void len_bounds (hegel_testcase *tc, bool early)
{
  struct hunt_env *  e = hunt_env_new (tc, early);
  struct ubifs_info *c = &e->c;
  int                quiet = hegel_draw_bool (tc);
  int                offs, room, type, ret;
  uint32_t           len;
  uint8_t *          buf;
  char               note[200];

  /* at least a common header (24 bytes) left */
  offs = 8 * hegel_draw_int (tc, 0, c->leb_size / 8 - 3);
  room = c->leb_size - offs;

  type = hegel_draw_int (tc, 0, UBIFS_NODE_TYPES_CNT);  /* CNT itself: unknown */
  if (type == UBIFS_NODE_TYPES_CNT)
    type = hegel_draw_int (tc, UBIFS_NODE_TYPES_CNT, 255);

  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:                       /* just past the room left */
    len = (uint32_t) room + (uint32_t) hegel_draw_int (tc, 1, 64);
    break;
  case 1:                       /* just below INT_MAX */
    len = (uint32_t) INT_MAX - (uint32_t) hegel_draw_int (tc, 0, offs + 64);
    break;
  case 2:                       /* negative as a signed 32-bit value */
    len = hegel_draw_bool (tc) ? 0x80000000u + (uint32_t) hegel_draw_int (tc, 0, 64)
                               : 0xFFFFFFFFu - (uint32_t) hegel_draw_int (tc, 0, 64);
    break;
  default:
    len = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
    break;
  }
  /* only lengths that do not fit; a fitting one is rare here */
  hegel_assume (tc, len > (uint32_t) INT_MAX || (int64_t) offs + len > c->leb_size);

  snprintf (note, sizeof (note),
            "%s table, leb_size %d, offs %d (room %d), node type %d, length field %u (%#x), "
            "quiet %d", early ? "early" : "late", c->leb_size, offs, room, type, len, len,
            quiet);
  hegel_note (tc, note);

  buf = malloc ((size_t) room);
  if (!buf)
    abort ();
  hunt_fill (buf, room, (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX));
  hunt_put_le32 (buf, UBIFS_NODE_MAGIC);
  hunt_put_le32 (buf + HUNT_CH_LEN, len);
  buf[HUNT_CH_TYPE] = (uint8_t) type;

  ret = ubifs_scan_a_node (c, buf, room, e->lnum, offs, quiet);
  HEGEL_ASSERT_EQ (ret, (int) SCANNED_A_CORRUPT_NODE,
                   "type %d, length field %u at offs %d with %d bytes left in the LEB", type,
                   len, offs, room);
  free (buf);
}

static void test_len_bounds_late (hegel_testcase *tc)
{
  len_bounds (tc, false);
}

static void test_len_bounds_early (hegel_testcase *tc)
{
  len_bounds (tc, true);
}

int main (void)
{
  int late = hegel_run_test_result_n (test_len_bounds_late, 3000);
  int early = hegel_run_test_result_n (test_len_bounds_early, 3000);

  return late || early;
}
