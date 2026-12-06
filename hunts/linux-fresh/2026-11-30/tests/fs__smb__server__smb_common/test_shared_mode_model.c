/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_smb_check_shared_mode()
** Property:  for opens of the file itself (no named streams), a new open is
**            refused with -EPERM exactly when some existing open of the same
**            inode through another struct file conflicts with it under the
**            share-access rules, in either direction: read/execute access
**            needs FILE_SHARE_READ of the other, write/append needs
**            FILE_SHARE_WRITE, delete needs FILE_SHARE_DELETE.  Opens that
**            ask only for attribute access neither violate nor impose a
**            share mode.  The inode's open list and its lock are left as
**            found.
** Contract:  MS-FSA 2.1.5.1.2.2 (the share-access check on open of an
**            existing file) / MS-SMB2 2.2.13 ShareAccess; "attribute only" is
**            ksmbd's own notion, smb2pdu.c:5147.  Callers smb2pdu.c:5182 and
**            oplock.c:1981 turn a negative result into
**            STATUS_SHARING_VIOLATION; the new open is already on the list
**            when they call (smb2pdu.c:5157-5159), as it is here.
** Inputs:    0..6 existing opens and the new one: DesiredAccess any non-empty
**            set of the fourteen file-specific rights (generic bits are
**            mapped away before, smb2pdu.c:4854), ShareAccess any of the
**            three share bits, attrib_only derived from DesiredAccess as
**            smb2pdu.c:5147 does; mostly one inode, sometimes a second one;
**            sometimes an existing entry shares the new open's struct file.
** Would catch: a share bit paired with the wrong access right; a direction
**            dropped (existing access against the new share mode); stopping
**            at the first non-conflicting open; skipping after the first
**            entry on another inode; returning with m_lock held.
** Artifact risk: the model's three (access, share) pairs are typed as numbers
**            from MS-SMB2 2.2.13 / 2.2.13.1.1, not taken from the kernel's
**            macros.  struct file / inode / ksmbd_inode are the stand-ins of
**            shim/ksmbd_shim.h, and down_read / up_read only count. */

#include "common.h"

#define MAX_OPENS 7

static const uint32_t access_bits[14] = {
  0x00000001, /* FILE_READ_DATA */       0x00000002, /* FILE_WRITE_DATA */
  0x00000004, /* FILE_APPEND_DATA */     0x00000008, /* FILE_READ_EA */
  0x00000010, /* FILE_WRITE_EA */        0x00000020, /* FILE_EXECUTE */
  0x00000040, /* FILE_DELETE_CHILD */    0x00000080, /* FILE_READ_ATTRIBUTES */
  0x00000100, /* FILE_WRITE_ATTRIBUTES */ 0x00010000, /* DELETE */
  0x00020000, /* READ_CONTROL */         0x00040000, /* WRITE_DAC */
  0x00080000, /* WRITE_OWNER */          0x00100000, /* SYNCHRONIZE */
};

struct open_desc {
  uint32_t daccess;
  uint32_t saccess;
  bool attrib_only;
  int inode;            /* 0 or 1 */
  int filp;             /* index of the struct file it uses */
};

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
  /* smb2pdu.c:5147: nothing but READ_ATTRIBUTES, WRITE_ATTRIBUTES, SYNCHRONIZE */
  o->attrib_only = !(o->daccess & ~(0x00000080u | 0x00000100u | 0x00100000u));
}

/* MS-FSA share-access check between two opens of the same stream. */
static bool
model_share_conflict (const struct open_desc * a, const struct open_desc * b)
{
  static const struct {
    uint32_t access;
    uint32_t share;
  } rule[3] = {
    { 0x00000001 | 0x00000020, 0x1 },   /* read data, execute : FILE_SHARE_READ   */
    { 0x00000002 | 0x00000004, 0x2 },   /* write data, append : FILE_SHARE_WRITE  */
    { 0x00010000,              0x4 },   /* delete             : FILE_SHARE_DELETE */
  };
  int k;

  for (k = 0; k < 3; k++)
    {
      if ((a->daccess & rule[k].access) && !(b->saccess & rule[k].share))
        return true;
      if ((b->daccess & rule[k].access) && !(a->saccess & rule[k].share))
        return true;
    }
  return false;
}

static void
test_shared_mode_model (hegel_testcase * tc)
{
  struct open_desc desc[MAX_OPENS];
  struct ksmbd_file fp[MAX_OPENS];
  struct file filp[MAX_OPENS];
  struct inode inode[2];
  struct ksmbd_inode ci;
  struct ksmbd_file * it;
  int n, i, cur, rc, expected = 0, listed = 0;
  char note[512];
  size_t used = 0;

  shim_reset ();
  n = hegel_draw_int (tc, 0, MAX_OPENS - 1);     /* existing opens */
  cur = n;                                       /* the new one */

  memset (fp, 0, sizeof (fp));
  memset (filp, 0, sizeof (filp));
  memset (inode, 0, sizeof (inode));
  memset (&ci, 0, sizeof (ci));
  INIT_LIST_HEAD (&ci.m_fp_list);

  draw_open (tc, &desc[cur]);
  desc[cur].inode = 0;
  desc[cur].filp = cur;
  for (i = 0; i < n; i++)
    {
      draw_open (tc, &desc[i]);
      desc[i].inode = hegel_draw_int (tc, 0, 7) == 0 ? 1 : 0;
      /* now and then the very struct file of the new open (same inode then) */
      desc[i].filp = i;
      if (hegel_draw_int (tc, 0, 7) == 0)
        {
          desc[i].filp = cur;
          desc[i].inode = 0;
        }
    }

  for (i = 0; i <= n; i++)
    {
      filp[i].f_inode = &inode[desc[i].inode];
      fp[i].filp = &filp[desc[i].filp];
      fp[i].f_ci = &ci;
      fp[i].daccess = cpu_to_le32 (desc[i].daccess);
      fp[i].saccess = cpu_to_le32 (desc[i].saccess);
      fp[i].attrib_only = desc[i].attrib_only;
      /* smb2pdu.c:5158: list_add, newest first; the new open is added last */
      list_add (&fp[i].node, &ci.m_fp_list);

      used += (size_t) snprintf (note + used, sizeof (note) - used,
                                 "%s[d=0x%06x s=%u attr=%d ino=%d filp=%d] ",
                                 i == cur ? "NEW" : "old", desc[i].daccess, desc[i].saccess,
                                 desc[i].attrib_only, desc[i].inode, desc[i].filp);
    }
  hegel_note (tc, note);

  for (i = 0; i < n; i++)
    {
      if (desc[i].inode != desc[cur].inode || desc[i].filp == desc[cur].filp)
        continue;                               /* another file, or the same open file */
      if (desc[i].attrib_only || desc[cur].attrib_only)
        continue;                               /* attribute-only opens do not take part */
      if (model_share_conflict (&desc[i], &desc[cur]))
        expected = -EPERM;
    }

  rc = ksmbd_smb_check_shared_mode (fp[cur].filp, &fp[cur]);

  HEGEL_ASSERT_EQ (rc, expected, "sharing check of the new open against %d existing", n);
  HEGEL_ASSERT_EQ (ci.m_lock.shim_readers, 0, "m_lock still held");
  HEGEL_ASSERT_EQ (ci.m_lock.shim_acquired, 1, "m_lock taken other than once");

  list_for_each_entry (it, &ci.m_fp_list, node)
    listed++;
  HEGEL_ASSERT_EQ (listed, n + 1, "the open list changed length");
  for (i = 0; i <= n; i++)
    {
      HEGEL_ASSERT_EQ (le32_to_cpu (fp[i].daccess), desc[i].daccess, "open %d daccess changed", i);
      HEGEL_ASSERT_EQ (le32_to_cpu (fp[i].saccess), desc[i].saccess, "open %d saccess changed", i);
    }
}

int
main (void)
{
  hegel_run_test_n (test_shared_mode_model, 3000);
  return 0;
}
