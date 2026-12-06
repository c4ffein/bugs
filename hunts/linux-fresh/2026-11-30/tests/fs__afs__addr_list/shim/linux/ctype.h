/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* <linux/ctype.h> for fs/afs/addr_list.c: isdigit() only, defined in
** afs_shim_base.h.  Shadows tools/include/linux/ctype.h, whose macros index
** a _ctype[] table that lives in tools/lib/ctype.c. */
#ifndef AFS_SHIM_LINUX_CTYPE_H
#define AFS_SHIM_LINUX_CTYPE_H
#include "afs_shim_base.h"
#endif
