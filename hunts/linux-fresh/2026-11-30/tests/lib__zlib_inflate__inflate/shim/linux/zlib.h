/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* <linux/zlib.h> for the userspace build: the kernel's own header, included
** by absolute path (ZT_KERNEL_ZLIB_H comes from the Makefile).  Nothing is
** reproduced here.  The kernel header has its own include guard. */
#ifndef ZT_KERNEL_ZLIB_H
#error "ZT_KERNEL_ZLIB_H is not defined: build through the module Makefile"
#endif
#include ZT_KERNEL_ZLIB_H
