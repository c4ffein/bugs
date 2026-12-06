/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_populate_dot_dotdot_entries()
** Property:  within one enumeration of a directory, "." is sent to the
**            client at most once and ".." at most once, whatever buffer
**            sizes the client uses for its QUERY_DIRECTORY requests; and an
**            entry that was sent is marked done (dot_dotdot[i]) when the
**            call returns.
** Contract:  MS-SMB2 3.3.5.18: a QUERY_DIRECTORY without SMB2_RESTART_SCANS /
**            SMB2_REOPEN continues the enumeration where the previous one
**            stopped, so each entry of the directory is returned once per
**            enumeration (MS-FSA, query directory).  struct ksmbd_file.dot_dotdot[]
**            (vfs_cache.h:160) exists to remember across requests that the
**            two synthetic entries have been returned; smb2pdu.c:6769 clears
**            it only when the enumeration has ended.
** Inputs:    as test_dot_dotdot_protocol.c: 1..6 requests on one handle,
**            entry sizes 16..120 bytes, OutputBufferLength drawn on the
**            8-byte grid around one and two entries (so "the entry fits
**            exactly" is drawn on purpose) or anywhere up to 4096.
** Would catch: an entry written to the response but not marked, which the
**            next request then returns again.  Reading smb_common.c:504-510:
**            after a successful callback the code leaves the loop on
**            `d_info->out_buf_len <= 0` BEFORE `dir->dot_dotdot[i] = 1`; the
**            callback has already written the entry and subtracted its size
**            (smb2pdu.c:5907 only refuses when the entry is LARGER than the
**            room), so an entry that fills the buffer exactly is sent and
**            stays unmarked.  A client that asks with OutputBufferLength
**            equal to the size of the "." entry would get "." on every
**            request.
** Artifact risk: expected red on the exact-fit case if the code is as read.
**            The claim rests on the callback's contract being the one
**            retyped in readdir_sim.h (equal size is accepted, larger is
**            -ENOSPC with out_buf_len = 0): check smb2pdu.c:5904-5910 and
**            6269-6272 before reporting.  Attribute-read failures are kept
**            out of this test (fail is drawn but a failed request sends
**            nothing, so it cannot cause a duplicate). */

#include "readdir_sim.h"

static void
test_dot_dotdot_once (hegel_testcase * tc)
{
  struct readdir_sim sim;
  struct readdir_req req;
  int n, r, i;

  shim_reset ();
  sim_init (tc, &sim);
  n = hegel_draw_int (tc, 1, 6);

  for (r = 0; r < n; r++)
    {
      sim_request (tc, &sim, &req);
      for (i = 0; i < 2; i++)
        {
          const char * name = i == 0 ? "." : "..";

          if (req.sent_now[i])
            HEGEL_ASSERT_EQ (sim.dir.dot_dotdot[i], 1,
                             "request %d sent \"%s\" (OutputBufferLength %d, entry %d bytes) "
                             "but did not mark it done", r, name, req.out_buf_len,
                             sim.entry_size[i]);
          HEGEL_ASSERT_LE (sim.sent[i], 1,
                           "\"%s\" was sent %ld times in one enumeration (request %d)",
                           name, sim.sent[i], r);
        }
    }
}

int
main (void)
{
  hegel_run_test_n (test_dot_dotdot_once, 3000);
  return 0;
}
