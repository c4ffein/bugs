/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Modified for hegel-c (2026-11-30): a userspace stand-in for
 * include/linux/sunrpc/sched.h of Linux v7.4-rc2.  Kept from the original:
 * the names of the two members of struct rpc_task that
 * net/sunrpc/auth_unix.c reads, and the prototype of rpc_task_gfp_mask()
 * (here always GFP_KERNEL: the shim allocator ignores GFP flags).
 *
 * SPDX-FileCopyrightText: 1996 Olaf Kirch <okir@monad.swb.de>
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef SHIM_LINUX_SUNRPC_SCHED_H
#define SHIM_LINUX_SUNRPC_SCHED_H

#include "kshim.h"
#include <linux/cred.h>

struct rpc_clnt;
struct rpc_rqst;

struct rpc_task {
  struct rpc_clnt *tk_client;
  struct rpc_rqst *tk_rqstp;
};

static inline gfp_t rpc_task_gfp_mask (void)
{
  return GFP_KERNEL;
}

#endif /* SHIM_LINUX_SUNRPC_SCHED_H */
