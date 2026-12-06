/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ubifs/scan.c  ubifs_scan(), ubifs_scan_a_node(),
**            ubifs_add_snod(), ubifs_end_scan(), ubifs_scan_destroy()
** Property:  a LEB filled by the kernel's own writers (ubifs_prepare_node,
**            ubifs_pad in io.c) scans back to exactly the nodes written, in
**            order, each with the offset, length, type, sequence number and
**            key it was written with; padding nodes and padding bytes are
**            skipped; endpt is where the written data ends.  The scan
**            succeeds if and only if the data ends on a min. I/O unit
**            boundary; otherwise it returns -EUCLEAN ("the LEB needs
**            recovery").  Nothing stays allocated after ubifs_scan_destroy.
** Contract:  scan.c:239-253 kernel-doc of ubifs_scan ("returns complete
**            information about its contents"); ubifs.h kernel-doc of struct
**            ubifs_scan_leb / ubifs_scan_node; scan.c:313 (empty space must
**            start at a min. I/O aligned offset); io.c:48-56 (nodes sit at
**            8-byte aligned addresses, the gap may hold rubbish, padding
**            nodes or padding bytes fill up to the min. I/O unit).  Callers
**            walk sleb->nodes and trust every field: gc.c:536,
**            replay.c:687, log.c:658.
** Inputs:    geometry: min. I/O 8..2048, LEB 15360..~19500 bytes (multiple
**            of min. I/O); scan start 8-byte aligned anywhere in the LEB,
**            biased to 0 and to the last 512 bytes; 0..24 items, each a
**            node of any non-padding type with a length its type allows
**            (minimum, maximum, the whole remaining room, or anywhere), or
**            a padding run after a node; lengths that are not multiples of
**            8 are common.  quiet is drawn.
** Would catch: advancing by len instead of ALIGN(len, 8); an off-by-one at
**            the LEB end (the `len >= 8` loop, a node ending exactly at
**            leb_size); a padding node counted as pad_len instead of
**            node_len + pad_len; the key read from the wrong offset or left
**            unset; endpt not at the end of data; a leaked scan node.
** Artifact risk: the writers are the real io.c ones, so a red here is a
**            disagreement between io.c and scan.c.  Layouts follow what the
**            writers emit (padding only after a node); shim/ubifs_shim.h
**            restates the node length table of super.c, post-superblock,
**            with the mkfs defaults fanout 8, key length 8, no hashes. */
#include "common.h"

static void test_scan_model (hegel_testcase *tc)
{
  struct hunt_env *      e = hunt_env_new (tc, false);
  struct ubifs_info *    c = &e->c;
  int                    start = hunt_draw_start (tc, c);
  int                    quiet = hegel_draw_bool (tc);
  struct hunt_layout *   L = hegel_alloc (tc, sizeof (*L));
  struct ubifs_scan_leb *sleb;
  uint8_t *              sbuf;
  char                   note[160];

  hunt_build_layout (tc, e, start, false, L);
  snprintf (note, sizeof (note),
            "leb_size %d, min_io %d, lnum %d, start %d, %d nodes, data ends at %d, quiet %d",
            c->leb_size, c->min_io_size, e->lnum, start, L->n, L->end, quiet);
  hegel_note (tc, note);

  sbuf = hunt_sbuf_new (c);
  sleb = ubifs_scan (c, e->lnum, start, sbuf, quiet);

  if (L->end % c->min_io_size == 0) {
    HEGEL_ASSERT (!IS_ERR (sleb), "a well-formed LEB was rejected with error %ld",
                  PTR_ERR (sleb));
    hunt_expect_layout (sleb, L);
    hunt_check_sleb (c, sleb, sbuf, e->lnum, start);
    /* the scan buffer holds the medium from `start` on, unchanged */
    HEGEL_ASSERT_BYTES_EQ (sbuf + start, e->flash + start, (size_t) (c->leb_size - start));
    ubifs_scan_destroy (sleb);
  } else {
    HEGEL_ASSERT (IS_ERR (sleb), "data ends at %d, off the min. I/O unit %d, but the scan "
                  "succeeded", L->end, c->min_io_size);
    HEGEL_ASSERT_EQ (PTR_ERR (sleb), -EUCLEAN);
  }
  HEGEL_ASSERT_EQ (hunt_live_allocs, 0, "allocations left after the scan was destroyed");
  free (sbuf);
}

int main (void)
{
  hegel_run_test_n (test_scan_model, 2000);
  return 0;
}
