/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ubifs/scan.c  ubifs_scan(), ubifs_start_scan(),
**            ubifs_add_snod(), ubifs_scan_destroy(): the error paths
** Property:  on a LEB a scan must accept, with one allocation made to fail
**            (or none) and the UBI read reporting 0, -EBADMSG or a hard
**            error:
**             - the allocation of the scan descriptor fails -> -ENOMEM;
**             - otherwise a hard read error is returned as it is;
**             - otherwise -EBADMSG is ignored (the data was read; the
**               checksums decide) and the scan lists every node, unless the
**               allocation for the k-th node fails -> -ENOMEM;
**            and in every case nothing stays allocated: after the error
**            return, or after ubifs_scan_destroy on success.  A successful
**            scan makes exactly 1 + nodes allocations and one read of
**            leb_size - offs bytes.
** Contract:  scan.c:122-123 and 141-152 (ubifs_start_scan: "a negative
**            error code on failure"; "we ignore integrity errors (EBASMSG)
**            because all the nodes are protected by CRC checksums");
**            scan.c:179 (ubifs_add_snod: "%0 on success and a negative
**            error code on failure"); scan.c:344-347 (the error exit
**            destroys the partial result).  Callers only test IS_ERR and
**            free nothing themselves on failure (gc.c:536, log.c:658,
**            master.c:101).
** Inputs:    a layout as in test_scan_model.c that ends on a min. I/O unit;
**            fail_at drawn before the call: -1 (none), 0 (the descriptor),
**            1..n (the k-th node), sometimes past the last allocation;
**            read error drawn from 0, -EBADMSG, -EIO, -ENOMEM, -ENODEV.
** Would catch: the descriptor leaked when the read fails; scan nodes leaked
**            when a later allocation fails; -EBADMSG treated as fatal; a
**            hard read error turned into -EUCLEAN (which would send the
**            caller into recovery on an I/O error).
** Artifact risk: shim/linux/slab.h fails exactly the fail_at-th allocation
**            attempt; ubi_read in common.h returns no data on a hard error
**            and the data on -EBADMSG, as ubi_leb_read does. */
#include "common.h"

static void test_scan_errors (hegel_testcase *tc)
{
  static const int       read_errs[] = { 0, 0, -EBADMSG, -EIO, -ENOMEM, -ENODEV };
  struct hunt_env *      e = hunt_env_new (tc, false);
  struct ubifs_info *    c = &e->c;
  int                    start = hunt_draw_start (tc, c);
  int                    quiet = hegel_draw_bool (tc);
  struct hunt_layout *   L = hegel_alloc (tc, sizeof (*L));
  struct ubifs_scan_leb *sleb;
  uint8_t *              sbuf;
  int                    read_err, fail_at;
  long                   expect;       /* 0: success, else the error */
  char                   note[200];

  hunt_build_layout (tc, e, start, true, L);
  HEGEL_ASSERT_EQ (L->end % c->min_io_size, 0, "test setup: the layout must end aligned");

  read_err = read_errs[hegel_draw_int (tc, 0, 5)];
  /* -1: no failure; 0: the descriptor; k: the k-th node; n + 1: never reached */
  fail_at = hegel_draw_int (tc, -1, L->n + 1);

  if (fail_at == 0)
    expect = -ENOMEM;
  else if (read_err != 0 && read_err != -EBADMSG)
    expect = read_err;
  else if (fail_at >= 1 && fail_at <= L->n)
    expect = -ENOMEM;
  else
    expect = 0;

  snprintf (note, sizeof (note),
            "leb_size %d, min_io %d, start %d, %d nodes up to %d, read error %d, "
            "allocation %d fails, quiet %d: expecting %ld",
            c->leb_size, c->min_io_size, start, L->n, L->end, read_err, fail_at, quiet,
            expect);
  hegel_note (tc, note);

  sbuf = hunt_sbuf_new (c);
  hunt_read_err = read_err;
  hunt_read_calls = 0;
  hunt_alloc_seq = 0;
  hunt_live_allocs = 0;
  hunt_fail_at = fail_at;

  sleb = ubifs_scan (c, e->lnum, start, sbuf, quiet);

  hunt_fail_at = -1;
  if (expect != 0) {
    HEGEL_ASSERT (IS_ERR (sleb), "the scan succeeded; expected error %ld", expect);
    HEGEL_ASSERT_EQ (PTR_ERR (sleb), expect);
    HEGEL_ASSERT_EQ (hunt_live_allocs, 0, "allocations left after the scan failed with %ld",
                     expect);
  } else {
    HEGEL_ASSERT (!IS_ERR (sleb), "the scan failed with %ld; expected success",
                  PTR_ERR (sleb));
    hunt_expect_layout (sleb, L);
    hunt_check_sleb (c, sleb, sbuf, e->lnum, start);
    HEGEL_ASSERT_EQ (hunt_alloc_seq, 1 + L->n, "allocations made by a successful scan");
    HEGEL_ASSERT_EQ (hunt_read_calls, 1, "reads of the LEB");
    ubifs_scan_destroy (sleb);
    HEGEL_ASSERT_EQ (hunt_live_allocs, 0, "allocations left after ubifs_scan_destroy");
  }
  free (sbuf);
}

int main (void)
{
  hegel_run_test_n (test_scan_errors, 2000);
  return 0;
}
