/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  __ksmbd_override_fsids(),
**            ksmbd_override_fsids(), ksmbd_revert_fsids()
** Property:  (success) the task runs with a new cred whose fsuid / fsgid are
**            the share's forced ids when set and the user's otherwise, whose
**            supplementary groups are exactly the user's, sorted, and whose
**            effective capabilities lost the filesystem set unless fsuid is
**            root; the previous cred is saved in work->saved_cred;
**            ksmbd_revert_fsids () restores it and releases the new cred and
**            its group list.  (failure) when prepare_kernel_cred () or
**            groups_alloc () fails the result is -ENOMEM, the task's cred and
**            work->saved_cred are untouched, and no cred or group_info is
**            left allocated.
** Contract:  callers (smb2pdu.c:6642 and every other request handler) pair
**            one ksmbd_override_fsids () with one ksmbd_revert_fsids () and
**            answer STATUS_NO_MEMORY on failure; set_groups () requires a
**            sorted list (groups_search () bisects); "force user" /
**            "force group" of ksmbd.conf (share_config.h:37-42, 0xffff =
**            not set); reference rules of kernel/cred.c: prepare_kernel_cred
**            returns one reference, abort_creds or put_cred drops it,
**            set_groups takes its own reference on the group_info.
** Inputs:    uid / gid anywhere in 32 bits with 0, 0xffff and 0xffffffff
**            drawn on purpose; 0..16 supplementary groups in an exact-size
**            heap array, duplicates allowed; force ids unset, 0 or anything;
**            the first or the second allocation failing, or none.
** Would catch: a cred leaked when groups_alloc () fails; a group_info
**            reference leaked or dropped twice; gid[] written past ngroups
**            (ASan: exactly ngroups slots) or sgid[] read past it; root's
**            capabilities kept for a non-root user; a forced id ignored;
**            work->saved_cred set on the failure path (the next revert would
**            install it).
** Artifact risk: the cred and group functions are counting stand-ins in
**            common.h written from kernel/cred.c and kernel/groups.c;
**            make_kuid / make_kgid are the identity (init_user_ns).  This
**            test sees the call sequence, not the real cred machinery. */

#include "common.h"

static unsigned int
draw_id (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 4))
    {
    case 0:  return 0;
    case 1:  return 0xffff;
    case 2:  return 0xffffffffu;
    case 3:  return (unsigned int) hegel_draw_int (tc, 1, 2000);
    default: return (unsigned int) hegel_draw_u64 (tc, 0, 0xffffffffu);
    }
}

static unsigned short
draw_force_id (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 2))
    {
    case 0:  return 0xffff;                               /* not set */
    case 1:  return 0;                                    /* force root */
    default: return (unsigned short) hegel_draw_int (tc, 0, 0xfffe);
    }
}

static int
cmp_gid (const void * a, const void * b)
{
  gid_t x = *(const gid_t *) a, y = *(const gid_t *) b;

  return (x > y) - (x < y);
}

static void
test_override_fsids (hegel_testcase * tc)
{
  struct ksmbd_work work;
  struct ksmbd_session sess;
  struct ksmbd_tree_connect tcon;
  struct ksmbd_share_config share;
  struct ksmbd_user user;
  struct cred previous;
  const struct cred * now;
  gid_t * sorted;
  unsigned int want_uid, want_gid;
  u64 full_caps;
  int fail_at, rc, i;
  bool via_tcon;
  char note[200];

  shim_reset ();
  memset (&work, 0, sizeof (work));
  memset (&sess, 0, sizeof (sess));
  memset (&tcon, 0, sizeof (tcon));
  memset (&share, 0, sizeof (share));
  memset (&user, 0, sizeof (user));
  memset (&previous, 0, sizeof (previous));

  user.uid = draw_id (tc);
  user.gid = draw_id (tc);
  user.ngroups = hegel_draw_int (tc, 0, 16);
  /* exactly ngroups entries: malloc (0) is a valid zero-size block under ASan */
  user.sgid = malloc ((size_t) user.ngroups * sizeof (gid_t));
  sorted = hegel_alloc (tc, ((size_t) user.ngroups + 1) * sizeof (gid_t));
  if (user.ngroups && !user.sgid)
    hegel_health_fail ("out of memory");
  for (i = 0; i < user.ngroups; i++)
    {
      user.sgid[i] = draw_id (tc);
      sorted[i] = user.sgid[i];
    }
  qsort (sorted, (size_t) user.ngroups, sizeof (gid_t), cmp_gid);

  share.force_uid = draw_force_id (tc);
  share.force_gid = draw_force_id (tc);
  fail_at = hegel_draw_int (tc, 0, 2);          /* 0: none; 1: the cred; 2: the group list */
  via_tcon = hegel_draw_bool (tc);

  want_uid = share.force_uid != 0xffff ? share.force_uid : user.uid;
  want_gid = share.force_gid != 0xffff ? share.force_gid : user.gid;

  snprintf (note, sizeof (note), "uid=%u gid=%u ngroups=%d force_uid=0x%x force_gid=0x%x fail_at=%d",
            user.uid, user.gid, user.ngroups, share.force_uid, share.force_gid, fail_at);
  hegel_note (tc, note);

  sess.user = &user;
  tcon.share_conf = &share;
  work.sess = &sess;
  work.tcon = &tcon;
  shim.current_cred = &previous;                /* what the task runs with */
  shim.cred_alloc_fail_at = fail_at;

  rc = via_tcon ? ksmbd_override_fsids (&work) : __ksmbd_override_fsids (&work, &share);

  if (fail_at)
    {
      HEGEL_ASSERT_EQ (rc, -ENOMEM, "allocation %d failed", fail_at);
      HEGEL_ASSERT (shim.current_cred == &previous, "the task's cred changed on failure");
      HEGEL_ASSERT (work.saved_cred == NULL, "saved_cred set on failure");
      HEGEL_ASSERT_EQ (shim.live_creds, 0, "cred leaked when allocation %d failed", fail_at);
      HEGEL_ASSERT_EQ (shim.live_groups, 0, "group_info leaked when allocation %d failed", fail_at);
      free (user.sgid);
      return;
    }

  HEGEL_ASSERT_EQ (rc, 0);
  now = shim.current_cred;
  HEGEL_ASSERT (now != NULL && now != &previous, "no new cred installed");
  HEGEL_ASSERT (work.saved_cred == &previous, "the previous cred was not saved");
  HEGEL_ASSERT_EQ (shim.live_creds, 1);
  HEGEL_ASSERT_EQ (now->shim_usage, 1, "references on the new cred");

  HEGEL_ASSERT_EQ (now->fsuid.val, want_uid, "fsuid");
  HEGEL_ASSERT_EQ (now->fsgid.val, want_gid, "fsgid");

  full_caps = ~0ULL >> 23;                      /* what prepare_kernel_cred hands out here */
  if (want_uid == 0)
    HEGEL_ASSERT_EQ (now->cap_effective.val, full_caps, "root keeps its capabilities");
  else
    HEGEL_ASSERT_EQ (now->cap_effective.val, full_caps & ~KSMBD_SHIM_CAP_FS_SET,
                     "a non-root fsuid must lose exactly the filesystem capabilities");

  HEGEL_ASSERT (now->group_info != NULL, "no group list on the new cred");
  HEGEL_ASSERT_EQ (shim.live_groups, 1);
  HEGEL_ASSERT_EQ (now->group_info->shim_usage, 1,
                   "the cred must hold the only reference on its group list");
  HEGEL_ASSERT_EQ (now->group_info->ngroups, user.ngroups);
  for (i = 0; i < user.ngroups; i++)
    HEGEL_ASSERT_EQ (now->group_info->gid[i].val, sorted[i],
                     "supplementary group %d of %d (sorted)", i, user.ngroups);

  ksmbd_revert_fsids (&work);

  HEGEL_ASSERT (shim.current_cred == &previous, "revert did not restore the previous cred");
  HEGEL_ASSERT (work.saved_cred == NULL, "saved_cred not cleared by revert");
  HEGEL_ASSERT_EQ (shim.live_creds, 0, "cred leaked after revert");
  HEGEL_ASSERT_EQ (shim.live_groups, 0, "group_info leaked after revert");
  HEGEL_ASSERT_EQ (shim.warn_count, 0);

  free (user.sgid);
}

int
main (void)
{
  hegel_run_test_n (test_override_fsids, 2000);
  return 0;
}
