/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_smb_negotiate_common() with
**            SMB2_NEGOTIATE_HE, ksmbd_negotiate_smb_dialect() (static),
**            ksmbd_lookup_dialect_by_id(), supported_protocol() (static)
** Property:  on a new connection (or one an SMB1 negotiate left waiting for
**            SMB2), conn->dialect becomes the greatest dialect of the client's
**            list that the configured [min, max] window admits, 0xffff when
**            there is none or when DialectCount does not fit in the PDU, and
**            smb2_handle_negotiate () runs once, under the connection lock,
**            its result returned.  On a connection in any other state the
**            request changes nothing: no handler call, conn->dialect kept,
**            no response, connection set to exiting.  The lock is released
**            on every path.
** Contract:  MS-SMB2 3.3.5.4 ("the greatest common dialect"); the comment at
**            smb_common.c:627-634 ("Do not allow a second SMB2 NEGOTIATE to
**            replace connection-wide state"); caller smb2misc.c:571.
** Inputs:    0..24 dialect ids (known ids and arbitrary u16), 0..16 trailing
**            bytes; DialectCount exact, or overstated by 1..4 so that it runs
**            into the trailing bytes or past the PDU; min/max protocol any
**            pair ksmbd.mountd can configure; every connection state.
** Would catch: picking the first or last listed dialect instead of the
**            greatest; ignoring min/max protocol; counting trailing bytes
**            past the PDU as dialects; a second negotiate overwriting
**            conn->dialect; a path that returns with the lock held.
** Artifact risk: smb2_handle_negotiate () and the lock are stubs
**            (common.h): the test sees what smb_common.c hands them, not what
**            smb2pdu.c then does. */

#include "common.h"

static const unsigned known_ids[] = { 0x0202, 0x0210, 0x02ff, 0x0300, 0x0302, 0x0311 };
static const int handle_rets[] = { 0, -EINVAL, -ENOMEM };

static void
test_negotiate_smb2 (hegel_testcase * tc)
{
  struct ksmbd_conn conn;
  struct ksmbd_work work;
  uint8_t * buf, * msg;
  size_t n, count, trailing, pdu_size, i;
  int status, rc, handle_ret;
  unsigned prior, expected;
  char note[160];

  shim_reset ();
  shim_draw_server_conf (tc);

  n = (size_t) hegel_draw_int (tc, 0, 24);
  trailing = (size_t) hegel_draw_int (tc, 0, 16);
  count = n;
  if (hegel_draw_bool (tc))
    count += (size_t) hegel_draw_int (tc, 1, 4);      /* overstated */
  pdu_size = 100 + 2 * n + trailing;

  buf = shim_alloc_request (pdu_size);
  msg = buf + 4;
  memcpy (msg, shim_smb2_magic, 4);
  shim_put_le16 (msg + 4, 64);                        /* header StructureSize */
  shim_put_le16 (msg + 64, 36);                       /* negotiate StructureSize */
  shim_put_le16 (msg + 66, (unsigned) count);
  for (i = 0; i < n; i++)
    {
      unsigned id = hegel_draw_bool (tc) ? known_ids[hegel_draw_int (tc, 0, 5)]
                                         : (unsigned) hegel_draw_int (tc, 0, 0xffff);

      shim_put_le16 (msg + 100 + 2 * i, id);
    }
  if (trailing)
    hegel_draw_bytes (tc, (int) trailing, (int) trailing, msg + 100 + 2 * n, (int) trailing);

  status = hegel_draw_int (tc, KSMBD_SESS_NEW, KSMBD_SESS_RELEASING);
  prior = known_ids[hegel_draw_int (tc, 0, 5)];
  handle_ret = handle_rets[hegel_draw_int (tc, 0, 2)];
  shim.handle_negotiate_ret = handle_ret;

  memset (&conn, 0, sizeof (conn));
  memset (&work, 0, sizeof (work));
  conn.status = status;
  conn.dialect = (__u16) prior;
  conn.request_buf = (char *) buf;
  conn.local_nls = SHIM_NLS;
  work.conn = &conn;
  work.request_buf = buf;

  snprintf (note, sizeof (note), "n=%zu DialectCount=%zu trailing=%zu status=%d min=%d max=%d",
            n, count, trailing, status, server_conf.min_protocol, server_conf.max_protocol);
  hegel_note (tc, note);

  rc = ksmbd_smb_negotiate_common (&work, SMB2_NEGOTIATE_HE);

  HEGEL_ASSERT_EQ (conn.shim_lock_depth, 0, "connection lock still held on return");
  HEGEL_ASSERT_EQ (shim.init_smb311_calls, 0);
  HEGEL_ASSERT_EQ (shim.init_neg_rsp_calls, 0);
  HEGEL_ASSERT_EQ (shim.pin_calls, 0);

  if (status == KSMBD_SESS_NEW || status == KSMBD_SESS_NEED_NEGOTIATE)
    {
      if (100 + 2 * count > pdu_size)
        expected = 0xffff;
      else
        expected = model_best_smb2_dialect (msg + 100, count);

      HEGEL_ASSERT_EQ (shim.handle_negotiate_calls, 1);
      HEGEL_ASSERT_EQ (shim.handle_negotiate_dialect, expected,
                       "dialect handed to smb2_handle_negotiate");
      HEGEL_ASSERT_EQ (conn.dialect, expected, "conn->dialect after negotiate");
      HEGEL_ASSERT_EQ (shim.handle_negotiate_lock_depth, 1,
                       "smb2_handle_negotiate must run under the connection lock");
      HEGEL_ASSERT_EQ (rc, handle_ret);
      HEGEL_ASSERT_EQ (conn.status, status, "negotiate_common itself must not change the state");
    }
  else
    {
      HEGEL_ASSERT_EQ (shim.handle_negotiate_calls, 0,
                       "a second SMB2 NEGOTIATE reached the handler in state %d", status);
      HEGEL_ASSERT_EQ (conn.dialect, prior,
                       "a second SMB2 NEGOTIATE replaced conn->dialect in state %d", status);
      HEGEL_ASSERT (work.send_no_response, "a rejected second negotiate must not be answered");
      HEGEL_ASSERT_EQ (conn.status, KSMBD_SESS_EXITING);
      HEGEL_ASSERT_EQ (rc, 0);
    }

  free (buf);
}

int
main (void)
{
  hegel_run_test_n (test_negotiate_smb2, 2000);
  return 0;
}
