/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_populate_dot_dotdot_entries()
** Property:  over any sequence of QUERY_DIRECTORY requests on one open
**            directory, after every call:
**            (1) every dentry reference taken (dget, dget_parent) has been
**                dropped, on success and on every error path;
**            (2) the return value is 0, the callback's -ENOSPC, or the error
**                of ksmbd_vfs_fill_dentry_attrs (), and a failed attribute
**                read sends nothing and marks nothing for that entry;
**            (3) an entry is marked done (dot_dotdot[i]) only if it was sent
**                in this call or the search pattern does not match it: a
**                mark without either would lose the entry for good;
**            (4) ".." is sent only once "." is done: "." precedes "..";
**            (5) with SMB2_RETURN_SINGLE_ENTRY at most one entry is sent and
**                no room is left for the caller to add files;
**            (6) success with room left means both entries are dealt with:
**                the function does not stop early for no reason;
**            (7) data_count is the size of what was sent, and out_buf_len
**                never goes negative.
** Contract:  MS-SMB2 3.3.5.18 (QUERY_DIRECTORY: entries in order, a single
**            entry when SMB2_RETURN_SINGLE_ENTRY is set); the caller
**            smb2pdu.c:6713-6728 ("reserve dot and dotdot entries in head of
**            buffer in first response") which treats -ENOSPC as "buffer
**            full" and goes on with d_info as left; dcache reference rules.
** Inputs:    1..6 requests; entry sizes 16..120 bytes; OutputBufferLength on
**            the 8-byte grid around one and two entries, or anything up to
**            4096; the single-entry flag; a pattern that matches each of the
**            two names or not; an attribute read that fails for one of them.
** Would catch: a dput missing on the pattern-mismatch or error path; an
**            entry marked done before it was sent, or although -ENOSPC came
**            back; ".." sent while "." is still pending; single-entry
**            requests returning two entries.
** Artifact risk: the entry callback, match_pattern (), the dcache and
**            ksmbd_vfs_fill_dentry_attrs () are stand-ins (readdir_sim.h,
**            common.h); the callback's buffer accounting is retyped from
**            smb2pdu.c:5904-5910 and 6269-6272.  "Each entry at most once"
**            is NOT asserted here: see test_dot_dotdot_once.c. */

#include "readdir_sim.h"

static void
test_dot_dotdot_protocol (hegel_testcase * tc)
{
  struct readdir_sim sim;
  struct readdir_req req;
  int n, r, i;

  shim_reset ();
  sim_init (tc, &sim);
  n = hegel_draw_int (tc, 1, 6);

  for (r = 0; r < n; r++)
    {
      long sent_total, sent_bytes;

      sim_request (tc, &sim, &req);
      sent_total = req.sent_now[0] + req.sent_now[1];
      sent_bytes = req.sent_now[0] * sim.entry_size[0] + req.sent_now[1] * sim.entry_size[1];

      /* (1) */
      HEGEL_ASSERT_EQ (sim.dentry.shim_refs, 1, "request %d: reference on the directory dentry", r);
      HEGEL_ASSERT_EQ (sim.parent.shim_refs, 1, "request %d: reference on the parent dentry", r);
      HEGEL_ASSERT_EQ (shim.dget_calls, shim.dput_calls, "request %d: dget vs dput", r);

      /* (2) */
      HEGEL_ASSERT (req.rc == 0 || req.rc == -ENOSPC || req.rc == SIM_FILL_ERROR,
                    "request %d: unexpected return value %d", r, req.rc);
      if (req.rc == SIM_FILL_ERROR)
        {
          HEGEL_ASSERT (req.fail >= 0, "request %d: an error nobody raised", r);
          HEGEL_ASSERT_EQ (req.sent_now[req.fail], 0, "request %d: sent despite the error", r);
          HEGEL_ASSERT_EQ (sim.dir.dot_dotdot[req.fail], req.marked_before[req.fail],
                           "request %d: marked despite the error", r);
        }

      for (i = 0; i < 2; i++)
        {
          HEGEL_ASSERT (sim.dir.dot_dotdot[i] == 0 || sim.dir.dot_dotdot[i] == 1,
                        "request %d: mark %d is %d", r, i, sim.dir.dot_dotdot[i]);
          HEGEL_ASSERT_GE (sim.dir.dot_dotdot[i], req.marked_before[i],
                           "request %d: mark %d was cleared", r, i);
          /* (3) */
          if (sim.dir.dot_dotdot[i] && !req.marked_before[i])
            HEGEL_ASSERT (req.sent_now[i] == 1 || !sim.match[i],
                          "request %d: entry %d marked done but neither sent nor filtered out",
                          r, i);
          /* a non-matching entry is never sent */
          if (!sim.match[i])
            HEGEL_ASSERT_EQ (req.sent_now[i], 0, "request %d: entry %d does not match", r, i);
          HEGEL_ASSERT_LE (req.sent_now[i], 1, "request %d: entry %d twice in one response", r, i);
        }

      /* (4) */
      if (req.sent_now[1])
        HEGEL_ASSERT_EQ (sim.dir.dot_dotdot[0], 1, "request %d: \"..\" sent with \".\" pending", r);

      /* (5) */
      if (req.flags & SMB2_RETURN_SINGLE_ENTRY)
        {
          HEGEL_ASSERT_LE (sent_total, 1, "request %d: single-entry request", r);
          if (sent_total == 1)
            HEGEL_ASSERT_EQ (req.d_info.out_buf_len, 0,
                             "request %d: room left after the single entry", r);
        }

      /* (6) */
      if (req.rc == 0 && req.d_info.out_buf_len > 0)
        HEGEL_ASSERT (sim.dir.dot_dotdot[0] == 1 && sim.dir.dot_dotdot[1] == 1,
                      "request %d: returned 0 with %d bytes left and marks %d/%d", r,
                      req.d_info.out_buf_len, sim.dir.dot_dotdot[0], sim.dir.dot_dotdot[1]);

      /* (7) */
      HEGEL_ASSERT_EQ (req.d_info.data_count, sent_bytes, "request %d: data_count", r);
      HEGEL_ASSERT_GE (req.d_info.out_buf_len, 0, "request %d: out_buf_len", r);
      HEGEL_ASSERT_LE (sent_bytes, req.out_buf_len, "request %d: more sent than asked for", r);
    }
}

int
main (void)
{
  hegel_run_test_n (test_dot_dotdot_protocol, 3000);
  return 0;
}
