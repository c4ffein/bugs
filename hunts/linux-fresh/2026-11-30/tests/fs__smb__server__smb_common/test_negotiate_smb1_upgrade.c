/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  the SMB1 multi-protocol negotiate, end
**            to end: ksmbd_init_smb_server(), smb1_server_ops (allocate_rsp_buf,
**            init_rsp_hdr, check_user_session, get_cmd_val),
**            ksmbd_verify_smb_message(), smb1_negotiate() ->
**            ksmbd_smb_negotiate_common(SMB_COM_NEGOTIATE),
**            ksmbd_lookup_dialect_by_name(), next_dialect(), smb_handle_negotiate()
** Property:  for an SMB_COM_NEGOTIATE whose DialectsArray is a list of
**            NUL-terminated dialect strings: conn->dialect is 0x02ff if
**            "SMB 2.???" is offered, else 0x0210 if "SMB 2.1" is offered and
**            the configuration admits SMB 2.1, else 0xffff.  With an SMB2
**            dialect the connection is upgraded (init_smb3_11_server and
**            init_smb2_neg_rsp once each, no SMB1 response).  Otherwise the
**            448-byte SMB1 response says "no dialect acceptable": DialectIndex
**            0xffff, WordCount 1, ByteCount 0, success status, the response
**            flag, and the request's Pid and Mid.  Locks are released, and
**            the negotiate consumes one credit.
** Contract:  MS-SMB2 3.3.5.3.1 (multi-protocol negotiate: "SMB 2.???" gets
**            0x02ff), MS-CIFS 2.2.4.52.2 (DialectIndex 0xffff = no dialect
**            acceptable; smb_common.h:89 says the same) and 2.2.3.1 (a
**            response echoes PID and MID).  The call order is server.c's:
**            queue_ksmbd_work (407), __handle_ksmbd_work (239-251),
**            __process_request (124-138).
** Inputs:    0..6 dialect strings from the names real clients send, near
**            misses of the two SMB2 names, the empty string and short random
**            strings; ByteCount exactly the array; 0..6 trailing bytes; the
**            rest of the header arbitrary; min/max protocol any configurable
**            pair; ksmbd_iov_pin_rsp failing or not.
** Would catch: matching a prefix or a substring instead of the whole name;
**            losing a dialect that follows an empty string; offering SMB 2.1
**            when min protocol excludes it; a response written past the
**            448-byte buffer; a wrong DialectIndex; a lock left held.
** Artifact risk: the dispatch sequence is retyped from server.c, and
**            init_smb3_11_server / init_smb2_neg_rsp / ksmbd_iov_pin_rsp are
**            stubs.  Arrays whose last string lacks its NUL are left to
**            test_negotiate_bytes.c: the kernel then reads the byte after
**            ByteCount, and what that should mean is not this test's claim. */

#include "common.h"

static const char * const dialect_pool[] = {
  "\2PC NETWORK PROGRAM 1.0",
  "\2LANMAN1.0",
  "\2LM1.2X002",
  "\2NT LM 0.12",
  "\2SMB 2.002",
  "\2SMB 2.1",
  "\2SMB 2.???",
  "\2SMB 2.??",          /* near misses */
  "\2SMB 2.????",
  "\2SMB 2.1 ",
  "\2SMB 2.",
  "SMB 2.1",
  "SMB 2.???",
  "\2smb 2.1",
  "",
};
#define POOL_SIZE ((int) (sizeof (dialect_pool) / sizeof (dialect_pool[0])))

static void
test_negotiate_smb1 (hegel_testcase * tc)
{
  struct ksmbd_conn conn;
  struct ksmbd_work work;
  struct smb_negotiate_req * req;
  struct smb_negotiate_rsp * rsp;
  uint8_t array[6 * 32];
  uint8_t * buf, * msg;
  size_t arr_len = 0, trailing, pdu_size;
  bool has_2x = false, has_21 = false, pin_fails;
  unsigned pid, mid, expected, credits_before;
  int n, i, rc;
  u16 cmd;
  char note[160];

  shim_reset ();
  shim_draw_server_conf (tc);

  n = hegel_draw_int (tc, 0, 6);
  for (i = 0; i < n; i++)
    {
      char s[32];
      int pick = hegel_draw_int (tc, 0, POOL_SIZE);     /* POOL_SIZE: a random string */

      if (pick < POOL_SIZE)
        strcpy (s, dialect_pool[pick]);
      else
        {
          int len = hegel_draw_int (tc, 0, 6), k;

          for (k = 0; k < len; k++)
            s[k] = (char) hegel_draw_int (tc, 1, 255);
          s[len] = '\0';
        }
      if (strcmp (s, "\2SMB 2.???") == 0)
        has_2x = true;
      if (strcmp (s, "\2SMB 2.1") == 0)
        has_21 = true;
      memcpy (array + arr_len, s, strlen (s) + 1);
      arr_len += strlen (s) + 1;
    }
  trailing = (size_t) hegel_draw_int (tc, 0, 6);
  pdu_size = 35 + arr_len + trailing;

  buf = shim_alloc_request (pdu_size);
  msg = buf + 4;
  hegel_draw_bytes (tc, 28, 28, msg + 5, 28);           /* header bytes 5..32 */
  memcpy (msg, shim_smb1_magic, 4);
  msg[4] = 0x72;                                        /* SMB_COM_NEGOTIATE */
  req = (struct smb_negotiate_req *) msg;
  pid = (unsigned) hegel_draw_int (tc, 0, 0xffff);
  mid = (unsigned) hegel_draw_int (tc, 0, 0xffff);
  req->hdr.Pid = cpu_to_le16 (pid);
  req->hdr.Mid = cpu_to_le16 (mid);
  req->ByteCount = cpu_to_le16 (arr_len);
  memcpy (req->DialectsArray, array, arr_len);
  if (trailing)
    hegel_draw_bytes (tc, (int) trailing, (int) trailing, msg + 35 + arr_len, (int) trailing);

  pin_fails = hegel_draw_bool (tc);
  shim.pin_ret = pin_fails ? -ENOMEM : 0;

  /* MS-CIFS 2.2.4.52.1: ByteCount is at least 2 */
  if (arr_len < 2)
    expected = 0xffff;
  else if (has_2x)
    expected = 0x02ff;
  else if (has_21 && model_conf_admits (2))
    expected = 0x0210;
  else
    expected = 0xffff;

  snprintf (note, sizeof (note), "strings=%d ByteCount=%zu trailing=%zu min=%d max=%d expect=0x%x",
            n, arr_len, trailing, server_conf.min_protocol, server_conf.max_protocol, expected);
  hegel_note (tc, note);

  memset (&conn, 0, sizeof (conn));
  memset (&work, 0, sizeof (work));
  conn.status = KSMBD_SESS_NEW;
  conn.need_neg = true;                                 /* connection.c:293 */
  conn.request_buf = (char *) buf;
  conn.local_nls = SHIM_NLS;
  conn.seq_bitmap[0] = 1;                               /* sequence number 0 is granted */
  conn.outstanding_credits = (unsigned) hegel_draw_int (tc, 0, 3);
  credits_before = conn.outstanding_credits;
  work.conn = &conn;
  work.request_buf = buf;

  rc = ksmbd_init_smb_server (&conn);
  HEGEL_ASSERT_EQ (rc, 0, "ksmbd_init_smb_server on a first SMB1 PDU");
  HEGEL_ASSERT (conn.ops && conn.cmds && conn.vals, "SMB1 server ops not installed");

  rc = conn.ops->allocate_rsp_buf (&work);
  HEGEL_ASSERT_EQ (rc, 0);
  HEGEL_ASSERT (work.response_buf != NULL, "no response buffer");
  rc = conn.ops->init_rsp_hdr (&work);
  HEGEL_ASSERT_EQ (rc, 0);
  rc = conn.ops->check_user_session (&work);
  HEGEL_ASSERT_EQ (rc, 0);

  rc = ksmbd_verify_smb_message (&work);
  HEGEL_ASSERT_EQ (rc, 0, "an SMB1 NEGOTIATE must verify");
  HEGEL_ASSERT_EQ (conn.credits_lock.shim_held, 0, "credits_lock still held");
  HEGEL_ASSERT_EQ (conn.outstanding_credits, credits_before + 1);
  HEGEL_ASSERT_EQ (shim.check_message_calls, 0, "an SMB1 PDU went to the SMB2 checker");

  cmd = conn.ops->get_cmd_val (&work);
  HEGEL_ASSERT_LT (cmd, conn.max_cmds);
  HEGEL_ASSERT (conn.cmds[cmd].proc != NULL, "no handler for command %u", cmd);
  rc = conn.cmds[cmd].proc (&work);

  HEGEL_ASSERT_EQ (conn.dialect, expected, "conn->dialect after the SMB1 negotiate");
  HEGEL_ASSERT_EQ (conn.shim_lock_depth, 0, "connection lock still held on return");
  HEGEL_ASSERT_EQ (shim.handle_negotiate_calls, 0);

  rsp = (struct smb_negotiate_rsp *) ((uint8_t *) work.response_buf + 4);
  HEGEL_ASSERT_BYTES_EQ (rsp->hdr.Protocol, shim_smb1_magic, 4);
  HEGEL_ASSERT_EQ (rsp->hdr.Command, 0x72);
  HEGEL_ASSERT (rsp->hdr.Flags & 0x80, "the response flag is not set");
  HEGEL_ASSERT_EQ (le16_to_cpu (rsp->hdr.Pid), pid, "response Pid");
  HEGEL_ASSERT_EQ (le16_to_cpu (rsp->hdr.Mid), mid, "response Mid");

  if (expected != 0xffff)
    {
      HEGEL_ASSERT_EQ (shim.init_smb311_calls, 1, "upgrade to SMB2: init_smb3_11_server");
      HEGEL_ASSERT_EQ (shim.init_neg_rsp_calls, 1, "upgrade to SMB2: init_smb2_neg_rsp");
      HEGEL_ASSERT_EQ (shim.pin_calls, 0, "an SMB1 response was pinned on an upgrade");
      HEGEL_ASSERT_EQ (rc, 0);
    }
  else
    {
      HEGEL_ASSERT_EQ (shim.init_smb311_calls, 0);
      HEGEL_ASSERT_EQ (shim.init_neg_rsp_calls, 0);
      HEGEL_ASSERT_EQ (shim.pin_calls, 1);
      HEGEL_ASSERT (shim.pin_ib == (void *) rsp, "pinned something other than the response");
      HEGEL_ASSERT_EQ (shim.pin_len, sizeof (struct smb_negotiate_rsp));
      HEGEL_ASSERT_LE (4 + sizeof (struct smb_negotiate_rsp), work.response_sz);
      if (pin_fails)
        HEGEL_ASSERT_EQ (rc, -ENOMEM);
      else
        {
          HEGEL_ASSERT_EQ (rc, 0);
          HEGEL_ASSERT_EQ (le16_to_cpu (rsp->DialectIndex), 0xffff,
                           "MS-CIFS: 0xffff = no dialect acceptable");
          HEGEL_ASSERT_EQ (rsp->hdr.WordCount, 1);
          HEGEL_ASSERT_EQ (le16_to_cpu (rsp->ByteCount), 0);
          HEGEL_ASSERT_EQ (le32_to_cpu (rsp->hdr.Status.CifsError), 0);
        }
    }

  shim_kfree (work.response_buf);
  HEGEL_ASSERT_EQ (shim.kzalloc_live, 0);
  free (buf);
}

int
main (void)
{
  hegel_run_test_n (test_negotiate_smb1, 2000);
  return 0;
}
