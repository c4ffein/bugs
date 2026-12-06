/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Modified for hegel-c (2026-11-30): a userspace stand-in for
 * include/linux/sunrpc/clnt.h and include/linux/sunrpc/xprt.h of Linux
 * v7.4-rc2.  Kept from the originals: the names and types of the three
 * members of struct rpc_clnt and the one member of struct rpc_rqst that
 * net/sunrpc/auth_unix.c reads.
 *
 * SPDX-FileCopyrightText: 1995, 1996 Olaf Kirch <okir@monad.swb.de>
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef SHIM_LINUX_SUNRPC_CLNT_H
#define SHIM_LINUX_SUNRPC_CLNT_H

#include "kshim.h"
#include <linux/cred.h>
#include <linux/sunrpc/auth.h>   /* UNX_MAXNODENAME, struct rpc_cred */

struct rpc_rqst {
  struct rpc_cred *rq_cred;
};

struct rpc_clnt {
  const struct cred *cl_cred;
  int                cl_nodelen;
  char               cl_nodename[UNX_MAXNODENAME + 1];
};

#endif /* SHIM_LINUX_SUNRPC_CLNT_H */
