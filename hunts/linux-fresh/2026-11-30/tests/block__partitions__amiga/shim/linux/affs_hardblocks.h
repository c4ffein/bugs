/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Forwards <linux/affs_hardblocks.h> to the kernel's own UAPI header, which
** is self-contained (it includes <linux/types.h> only).  Nothing is copied:
** the Makefile passes the path of the file in the checkout.
*/
#ifndef HUNT_SHIM_LINUX_AFFS_HARDBLOCKS_H
#define HUNT_SHIM_LINUX_AFFS_HARDBLOCKS_H

#ifndef KERNEL_AFFS_HARDBLOCKS_H
#error "build with -DKERNEL_AFFS_HARDBLOCKS_H='\"<kernel>/include/uapi/linux/affs_hardblocks.h\"' (see Makefile)"
#endif
#include KERNEL_AFFS_HARDBLOCKS_H

#endif
