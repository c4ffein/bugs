/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Modified for hegel-c (2026-11-30): userspace stand-ins for the three
 * functions of net/sunrpc/auth.c (Linux v7.4-rc2) that
 * net/sunrpc/auth_unix.c links against.  rpcauth_init_cred() follows the
 * original (auth.c:592): it sets every member the original sets, with the
 * list nodes initialised by hand and cr_expire set to 0 (no jiffies here),
 * and takes one reference on the struct cred.  The two wrap/unwrap helpers
 * are only named in unix_credops and are not under test: calling one fails
 * the test.
 *
 * SPDX-FileCopyrightText: 1996 Olaf Kirch <okir@monad.swb.de>
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef SHIM_SUNRPC_AUTH_STANDINS_H
#define SHIM_SUNRPC_AUTH_STANDINS_H

#include "kshim.h"
#include <linux/cred.h>
#include <linux/sunrpc/auth.h>

void rpcauth_init_cred (struct rpc_cred *cred, const struct auth_cred *acred,
                        struct rpc_auth *auth, const struct rpc_credops *ops)
{
  cred->cr_hash.next = NULL;
  cred->cr_hash.pprev = NULL;
  cred->cr_lru.next = &cred->cr_lru;
  cred->cr_lru.prev = &cred->cr_lru;
  refcount_set (&cred->cr_count, 1);
  cred->cr_auth = auth;
  cred->cr_flags = 0;
  cred->cr_ops = ops;
  cred->cr_expire = 0;
  cred->cr_cred = get_cred (acred->cred);
}

int rpcauth_wrap_req_encode (struct rpc_task *task, struct xdr_stream *xdr)
{
  (void) task;
  (void) xdr;
  hegel_fail ("rpcauth_wrap_req_encode called: not part of these tests");
  return -EIO;
}

int rpcauth_unwrap_resp_decode (struct rpc_task *task, struct xdr_stream *xdr)
{
  (void) task;
  (void) xdr;
  hegel_fail ("rpcauth_unwrap_resp_decode called: not part of these tests");
  return -EIO;
}

#endif /* SHIM_SUNRPC_AUTH_STANDINS_H */
