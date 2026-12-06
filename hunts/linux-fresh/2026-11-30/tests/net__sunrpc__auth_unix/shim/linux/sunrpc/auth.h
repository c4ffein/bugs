/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* <linux/sunrpc/auth.h>: the kernel's own header, included from the checkout
** (the Makefile passes its path), so struct rpc_auth, struct rpc_cred, the
** ops tables and UNX_CALLSLACK / UNX_NGROUPS / NUL_REPLYSLACK are the real
** ones.  Its seven includes resolve to stand-ins in shim/. */
#ifndef SHIM_FWD_LINUX_SUNRPC_AUTH_H
#define SHIM_FWD_LINUX_SUNRPC_AUTH_H

#include "kshim.h"

#ifndef KHDR_SUNRPC_AUTH_H
#error "build with the module Makefile: it defines KHDR_SUNRPC_AUTH_H"
#endif
#include KHDR_SUNRPC_AUTH_H

#endif /* SHIM_FWD_LINUX_SUNRPC_AUTH_H */
