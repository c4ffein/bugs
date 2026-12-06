/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* <linux/inet.h> for fs/afs/addr_list.c.  The two functions it uses,
** in4_pton() and in6_pton(), are the kernel's own: the Makefile cuts them
** out of net/core/utils.c into ksrc/inet_pton.inc, and common.h includes
** that before the file under test, so they are defined (and declared) by
** then.  Nothing to add here. */
#ifndef AFS_SHIM_LINUX_INET_H
#define AFS_SHIM_LINUX_INET_H
#include "afs_shim_base.h"
#endif
