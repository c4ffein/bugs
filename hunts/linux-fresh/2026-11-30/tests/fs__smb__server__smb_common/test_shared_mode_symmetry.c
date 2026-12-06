/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_smb_check_shared_mode()
** Property:  whether two opens of one file may coexist does not depend on
**            which of them came first: checking B against an existing A gives
**            the same verdict as checking A against an existing B.  Each of
**            the two is an open of the file itself or of a named stream.
** Contract:  the share-access check of MS-FSA 2.1.5.1.2.2 compares the new
**            open's access with the existing share modes AND the existing
**            access with the new share mode, which makes it symmetric; the
**            six tests at smb_common.c:722-781 are written as three such
**            pairs.  If "A then B" is refused while "B then A" yields both
**            handles open, the refusal protects nothing.
** Inputs:    two opens of the same inode through different struct files;
**            each on the default stream or on stream "s1" / "s2", with any
**            non-empty set of the fourteen file-specific access rights, any
**            ShareAccess, attrib_only derived as smb2pdu.c:5147 does.
** Would catch: a check applied in one direction only.  Reading
**            smb_common.c:731-736: when the EXISTING open is a stream and the
**            new one is the file itself, everything after the first test is
**            skipped ("Only check FILE_SHARE_DELETE if stream opened and
**            normal file opened"); when the existing open is the file and the
**            new one is a stream, all six tests run.  So an exclusive open of
**            "file:s1" followed by a read open of "file" passes, and the same
**            two opens in the other order are a sharing violation.
** Artifact risk: expected red for a (file, stream) pair if the code is as
**            read; green for two opens of the same kind.  Which of the two
**            orders is the intended behaviour is for upstream to say (on
**            Windows, share modes of different streams do not interact
**            except for delete access): this test only states that the answer
**            must not depend on the order.  The caller also runs
**            ksmbd_has_stream_without_delete_share () (smb2pdu.c:5167), which
**            adds a delete-only check in one direction and does not remove
**            the asymmetry for read and write. */

#include "common.h"

static const uint32_t access_bits[14] = {
  0x00000001, 0x00000002, 0x00000004, 0x00000008, 0x00000010, 0x00000020, 0x00000040,
  0x00000080, 0x00000100, 0x00010000, 0x00020000, 0x00040000, 0x00080000, 0x00100000,
};

struct open_desc {
  uint32_t daccess;
  uint32_t saccess;
  bool attrib_only;
  int stream;           /* 0: the file itself; 1, 2: named stream "s1", "s2" */
};

static char stream_names[3][4] = { "", "s1", "s2" };

static void
draw_open (hegel_testcase * tc, struct open_desc * o)
{
  int mask = hegel_draw_int (tc, 1, (1 << 14) - 1);
  int b;

  o->daccess = 0;
  for (b = 0; b < 14; b++)
    if (mask & (1 << b))
      o->daccess |= access_bits[b];
  o->saccess = (uint32_t) hegel_draw_int (tc, 0, 7);
  o->attrib_only = !(o->daccess & ~(0x00000080u | 0x00000100u | 0x00100000u));
  o->stream = hegel_draw_int (tc, 0, 2);
}

/* The verdict for `incoming` when `existing` is already open. */
static int
check_after (const struct open_desc * existing, const struct open_desc * incoming)
{
  const struct open_desc * d[2] = { existing, incoming };
  struct ksmbd_file fp[2];
  struct file filp[2];
  struct inode inode;
  struct ksmbd_inode ci;
  int i, rc;

  memset (fp, 0, sizeof (fp));
  memset (filp, 0, sizeof (filp));
  memset (&inode, 0, sizeof (inode));
  memset (&ci, 0, sizeof (ci));
  INIT_LIST_HEAD (&ci.m_fp_list);
  for (i = 0; i < 2; i++)
    {
      filp[i].f_inode = &inode;
      fp[i].filp = &filp[i];
      fp[i].f_ci = &ci;
      fp[i].daccess = cpu_to_le32 (d[i]->daccess);
      fp[i].saccess = cpu_to_le32 (d[i]->saccess);
      fp[i].attrib_only = d[i]->attrib_only;
      fp[i].stream.name = d[i]->stream ? stream_names[d[i]->stream] : NULL;
      list_add (&fp[i].node, &ci.m_fp_list);
    }

  rc = ksmbd_smb_check_shared_mode (fp[1].filp, &fp[1]);
  HEGEL_ASSERT_EQ (ci.m_lock.shim_readers, 0, "m_lock still held");
  HEGEL_ASSERT (rc == 0 || rc == -EPERM, "unexpected return value %d", rc);
  return rc;
}

static void
test_shared_mode_symmetry (hegel_testcase * tc)
{
  struct open_desc a, b;
  int a_then_b, b_then_a;
  char note[200];

  shim_reset ();
  draw_open (tc, &a);
  draw_open (tc, &b);

  snprintf (note, sizeof (note),
            "A: stream=%d access=0x%06x share=%u attr=%d | B: stream=%d access=0x%06x share=%u attr=%d",
            a.stream, a.daccess, a.saccess, a.attrib_only,
            b.stream, b.daccess, b.saccess, b.attrib_only);
  hegel_note (tc, note);

  a_then_b = check_after (&a, &b);
  b_then_a = check_after (&b, &a);

  HEGEL_ASSERT_EQ (a_then_b, b_then_a,
                   "opening B after A gives %d, opening A after B gives %d", a_then_b, b_then_a);
}

int
main (void)
{
  hegel_run_test_n (test_shared_mode_symmetry, 3000);
  return 0;
}
