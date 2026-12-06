/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Modified for hegel-c (2026-11-30): a userspace stand-in for
 * include/linux/cred.h of Linux v7.4-rc2.  Kept from the original: struct
 * group_info, and the names of the five members of struct cred that
 * net/sunrpc/auth_unix.c and its stand-in helpers read (usage, fsuid, fsgid,
 * group_info, user_ns).  The usage count is a plain refcount here, and
 * get_cred() / put_cred() were written for the tests: put_cred() never frees
 * (the test owns the struct cred and holds one reference for its lifetime).
 *
 * SPDX-FileCopyrightText: 2008 Red Hat, Inc.
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef SHIM_LINUX_CRED_H
#define SHIM_LINUX_CRED_H

#include "kshim.h"

struct group_info {
  refcount_t usage;
  int        ngroups;
  kgid_t     gid[];
};

struct cred {
  refcount_t             usage;
  kuid_t                 fsuid;
  kgid_t                 fsgid;
  struct user_namespace *user_ns;
  struct group_info     *group_info;
};

static inline const struct cred *get_cred (const struct cred *cred)
{
  struct cred *nonconst_cred = (struct cred *) cred;

  if (nonconst_cred == NULL)
    return NULL;
  refcount_inc (&nonconst_cred->usage);
  return cred;
}

static inline void put_cred (const struct cred *cred)
{
  struct cred *nonconst_cred = (struct cred *) cred;

  if (nonconst_cred == NULL)
    return;
  if (nonconst_cred->usage.refs <= 1)
    hegel_fail ("put_cred dropped a reference the caller did not hold "
                "(the test's own reference would be the one released)");
  nonconst_cred->usage.refs--;
}

#endif /* SHIM_LINUX_CRED_H */
