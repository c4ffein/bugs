/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ubifs/scan.c  ubifs_scan_a_node() (scan.c:57-113)
** Property:  ubifs_scan_a_node (c, buf, len, ...) reads only buf[0 .. len).
**            When the buffer holds the first len bytes of a node whose
**            header says it is longer than len, the node cannot be
**            verified: the result is SCANNED_A_CORRUPT_NODE or
**            SCANNED_GARBAGE, never SCANNED_A_NODE, and nothing past the
**            buffer is read (the buffer is an exact-size heap block: ASan).
** Contract:  scan.c:49-50 kernel-doc: "@buf: buffer to scan", "@len: length
**            of buffer"; scan.c:73 already answers SCANNED_GARBAGE when the
**            buffer cannot hold a common header.  A real caller passes a
**            buffer shorter than the node the medium may hold:
**            recovery.c:799-815 get_cs_sqnum () reads UBIFS_CS_NODE_SZ (32)
**            bytes into a 32-byte kmalloc and calls ubifs_scan_a_node (c,
**            cs_node, UBIFS_CS_NODE_SZ, lnum, offs, 0); it checks that the
**            node is a commit start node only afterwards.
**            recovery.c:1005 (clean_an_unclean_leb) passes len = what was
**            read of the LEB, less than leb_size - offs.
** Inputs:    what the medium holds at (lnum, offs) is untrusted.  Here it
**            is a well-formed node of any non-padding type, of a length its
**            type allows and that fits in the LEB, written by
**            ubifs_prepare_node; the buffer holds its first len bytes, with
**            24 <= len < node length, and len = 32 (the get_cs_sqnum case)
**            half of the time.
** Would catch: the checksum being computed over the header's length without
**            comparing it with the buffer length (ubifs_check_node gets the
**            buffer length only for its dump: io.c:244-309).
** Artifact risk: if upstream reads @len as "the caller guarantees the whole
**            node is there", the same over-read is get_cs_sqnum's instead
**            (recovery.c:815): this test then stands as the witness for
**            that call site.  crc32 in shim/linux/crc32.h reads the bytes
**            one by one, like any CRC. */
#include "common.h"

static void test_short_buf (hegel_testcase *tc)
{
  struct hunt_env *  e = hunt_env_new (tc, false);
  struct ubifs_info *c = &e->c;
  int                quiet = hegel_draw_bool (tc);
  int                type = hunt_scan_types[hegel_draw_int (tc, 0, HUNT_N_SCAN_TYPES - 1)];
  int                lo, hi, node_len, offs, len, ret;
  struct hunt_snod   written;
  uint8_t *          buf;
  char               note[200];

  hunt_type_range (c, type, &lo, &hi);
  if (hi > lo + 600)
    hi = lo + 600;
  node_len = hegel_draw_bool (tc) ? lo : hegel_draw_int (tc, lo, hi);
  /* An authentication node may be a bare 24-byte header (its range is
  ** 24..88); every other type is at least 32 bytes.  Keep the node longer
  ** than the shortest buffer ubifs_scan_a_node looks into (24 bytes). */
  if (node_len < 32)
    node_len = 32;

  /* anywhere the whole node fits (node_len <= 4096, the LEB is >= 15360) */
  offs = 8 * hegel_draw_int (tc, 0, (c->leb_size - ALIGN (node_len, 8)) / 8);
  hunt_put_node (tc, c, e->flash, offs, type, node_len, &written);

  /* 24 <= len < node_len */
  if (node_len > 32 && hegel_draw_bool (tc))
    len = 32;                   /* UBIFS_CS_NODE_SZ, as get_cs_sqnum () */
  else
    len = hegel_draw_int (tc, 24, node_len - 1);

  snprintf (note, sizeof (note),
            "leb_size %d, node type %d of %d bytes at offs %d, buffer of %d bytes, quiet %d",
            c->leb_size, type, node_len, offs, len, quiet);
  hegel_note (tc, note);

  buf = malloc ((size_t) len);
  if (!buf)
    abort ();
  memcpy (buf, e->flash + offs, (size_t) len);

  ret = ubifs_scan_a_node (c, buf, len, e->lnum, offs, quiet);
  HEGEL_ASSERT (ret == SCANNED_A_CORRUPT_NODE || ret == SCANNED_GARBAGE,
                "a %d-byte node of type %d seen through a %d-byte buffer was scanned as %d",
                node_len, type, len, ret);
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_short_buf, 1000);
  return 0;
}
