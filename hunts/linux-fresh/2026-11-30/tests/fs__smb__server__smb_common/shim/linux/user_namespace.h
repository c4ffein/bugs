/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Satisfies `#include <linux/user_namespace.h>`, the only <...> include of
** fs/smb/server/smb_common.c itself.  What that file needs from it
** (init_user_ns, make_kuid, make_kgid) is declared by shim/ksmbd_shim.h,
** which common.h includes before the kernel file. */
#ifndef HEGEL_SHIM_LINUX_USER_NAMESPACE_H
#define HEGEL_SHIM_LINUX_USER_NAMESPACE_H

#include "ksmbd_shim.h"

#endif
