/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/user_namespace.h>: struct user_namespace, init_user_ns
** and the id mapping are in shim/kshim.h; struct cred (whose user_ns the
** target reads) is in shim/linux/cred.h. */
#include "kshim.h"
#include <linux/cred.h>
