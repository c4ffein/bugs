/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* <linux/slab.h> for fs/afs/addr_list.c: the counting allocator of
** afs_shim_base.h (kzalloc_flex, kfree).  Shadows tools/include/linux/slab.h,
** whose kmalloc lives in tools/lib/slab.c and has no kzalloc_flex. */
#ifndef AFS_SHIM_LINUX_SLAB_H
#define AFS_SHIM_LINUX_SLAB_H
#include "afs_shim_base.h"
#endif
