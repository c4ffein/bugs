/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* <linux/sunrpc/msg_prot.h>: the kernel's own header, included from the
** checkout (the Makefile passes its path): RPC_AUTH_* flavors,
** RPC_MAX_AUTH_SIZE, RPC_CALLHDRSIZE, RPC_REPHDRSIZE.  It needs u32 and
** __be32 (kshim.h) and includes <linux/inet.h> (an empty stand-in). */
#ifndef SHIM_FWD_LINUX_SUNRPC_MSG_PROT_H
#define SHIM_FWD_LINUX_SUNRPC_MSG_PROT_H

#include "kshim.h"

#ifndef KHDR_SUNRPC_MSG_PROT_H
#error "build with the module Makefile: it defines KHDR_SUNRPC_MSG_PROT_H"
#endif
#include KHDR_SUNRPC_MSG_PROT_H

#endif /* SHIM_FWD_LINUX_SUNRPC_MSG_PROT_H */
