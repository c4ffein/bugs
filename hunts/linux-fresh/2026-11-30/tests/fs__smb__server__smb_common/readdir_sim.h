/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* A directory handle under a sequence of SMB2 QUERY_DIRECTORY requests, as
** far as ksmbd_populate_dot_dotdot_entries () is concerned.  Shared by
** test_dot_dotdot_protocol.c and test_dot_dotdot_once.c.
**
** What smb2_query_dir () does around the call (smb2pdu.c:6699-6722):
**   - a fresh, zeroed ksmbd_dir_info per request; out_buf_len is the
**     client's OutputBufferLength (capped; never negative), flags its Flags;
**   - the open directory (struct ksmbd_file, with its dot_dotdot[2] marks)
**     lives across requests; the marks are only cleared when the whole
**     enumeration has ended (smb2pdu.c:6769), which this model never reaches:
**     the directory is taken to hold more files than the client reads;
**   - the entry callback is smb2_populate_readdir_entry (), whose buffer
**     accounting is (smb2pdu.c:5904-5910, 6269-6272): an entry needs
**     ALIGN (struct size + name, 8) bytes; if that is more than out_buf_len
**     it sets out_buf_len = 0 and returns -ENOSPC without writing; else it
**     writes the entry and subtracts its size.  sim_populate_entry () below
**     does exactly that accounting and counts the entry as sent to the
**     client. */

#ifndef FS_SMB_SERVER_SMB_COMMON_READDIR_SIM_H
#define FS_SMB_SERVER_SMB_COMMON_READDIR_SIM_H

#include "common.h"

struct readdir_sim {
  struct ksmbd_conn conn;
  struct ksmbd_work work;
  struct inode inode;
  struct dentry parent;
  struct dentry dentry;
  struct file filp;
  struct ksmbd_file dir;
  char pattern[4];
  int entry_size[2];            /* bytes a "." / ".." entry takes, a multiple of 8 */
  bool match[2];                /* does the search pattern match "." / ".." */
  long sent[2];                 /* how often each was written to a response */
};

/* One request and what it did. */
struct readdir_req {
  int out_buf_len;              /* as given */
  int flags;
  int fail;                     /* -1, or the entry whose attributes cannot be read */
  int rc;
  int marked_before[2];
  long sent_now[2];
  struct ksmbd_dir_info d_info; /* as left by the call */
};

#define SIM_FILL_ERROR (-EACCES)

static struct readdir_sim * sim_current;

static int
sim_populate_entry (struct ksmbd_conn * conn, int info_level, struct ksmbd_dir_info * d_info,
                    struct ksmbd_kstat * ksmbd_kstat)
{
  struct readdir_sim * sim = sim_current;
  int which, need;

  if (d_info->name_len == 1 && memcmp (d_info->name, ".", 1) == 0)
    which = 0;
  else if (d_info->name_len == 2 && memcmp (d_info->name, "..", 2) == 0)
    which = 1;
  else
    {
      hegel_fail ("the entry callback was given a name other than \".\" and \"..\"");
      return -EINVAL;
    }
  if (conn != &sim->conn)
    hegel_fail ("the entry callback was given another connection");
  if (!ksmbd_kstat || !ksmbd_kstat->kstat)
    hegel_fail ("the entry callback was given no kstat");

  need = sim->entry_size[which];
  if (need > d_info->out_buf_len)
    {
      d_info->out_buf_len = 0;
      return -ENOSPC;
    }
  sim->sent[which]++;
  d_info->last_entry_offset = d_info->data_count;
  d_info->data_count += need;
  d_info->out_buf_len -= need;
  return 0;
}

static void
sim_init (hegel_testcase * tc, struct readdir_sim * sim)
{
  memset (sim, 0, sizeof (*sim));
  sim->parent.shim_refs = 1;
  sim->dentry.shim_refs = 1;
  sim->dentry.shim_parent = &sim->parent;
  sim->filp.f_path.dentry = &sim->dentry;
  sim->filp.f_inode = &sim->inode;
  sim->dir.filp = &sim->filp;
  sim->conn.local_nls = SHIM_NLS;
  sim->work.conn = &sim->conn;
  strcpy (sim->pattern, "*");

  /* FileNamesInformation is 12 + 2 -> 16 bytes for ".", the id/both levels
  ** go up to 104 + 2 -> 112; ".." has two more name bytes, so the same
  ** size or the next multiple of 8. */
  sim->entry_size[0] = 8 * hegel_draw_int (tc, 2, 14);
  sim->entry_size[1] = sim->entry_size[0] + (hegel_draw_bool (tc) ? 8 : 0);
  sim->match[0] = hegel_draw_int (tc, 0, 7) != 0;       /* mostly "*" */
  sim->match[1] = hegel_draw_int (tc, 0, 7) != 0;
  shim.match_dot = sim->match[0];
  shim.match_dotdot = sim->match[1];
  sim_current = sim;
}

/* Draw one request and run it. */
static void
sim_request (hegel_testcase * tc, struct readdir_sim * sim, struct readdir_req * req)
{
  int both = sim->entry_size[0] + sim->entry_size[1];
  long sent_before[2] = { sim->sent[0], sim->sent[1] };
  char note[200];

  memset (req, 0, sizeof (*req));
  /* buffer sizes on the 8-byte grid around one and two entries, on purpose:
  ** "fits exactly" is the boundary; otherwise anything a client may ask */
  if (hegel_draw_bool (tc))
    req->out_buf_len = 8 * hegel_draw_int (tc, 0, both / 8 + 2);
  else
    req->out_buf_len = hegel_draw_int (tc, 0, 4096);
  req->flags = hegel_draw_bool (tc) ? SMB2_RETURN_SINGLE_ENTRY : 0;
  req->fail = hegel_draw_int (tc, 0, 9) == 0 ? hegel_draw_int (tc, 0, 1) : -1;
  req->marked_before[0] = sim->dir.dot_dotdot[0];
  req->marked_before[1] = sim->dir.dot_dotdot[1];

  shim.fill_fail_dentry = req->fail == 0 ? &sim->dentry : req->fail == 1 ? &sim->parent : NULL;
  shim.fill_fail_err = SIM_FILL_ERROR;

  req->d_info.out_buf_len = req->out_buf_len;
  req->d_info.flags = req->flags;

  snprintf (note, sizeof (note),
            "request: OutputBufferLength=%d flags=0x%x fail=%d | sizes %d/%d match %d/%d marks %d/%d",
            req->out_buf_len, req->flags, req->fail, sim->entry_size[0], sim->entry_size[1],
            sim->match[0], sim->match[1], req->marked_before[0], req->marked_before[1]);
  hegel_note (tc, note);

  req->rc = ksmbd_populate_dot_dotdot_entries (&sim->work, 0, &sim->dir, &req->d_info,
                                               sim->pattern, sim_populate_entry);
  req->sent_now[0] = sim->sent[0] - sent_before[0];
  req->sent_now[1] = sim->sent[1] - sent_before[1];
}

#endif /* FS_SMB_SERVER_SMB_COMMON_READDIR_SIM_H */
