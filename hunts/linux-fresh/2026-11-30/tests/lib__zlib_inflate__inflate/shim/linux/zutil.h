/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* <linux/zutil.h> for the userspace build: the kernel's own header, included
** by absolute path (ZT_KERNEL_ZUTIL_H comes from the Makefile).  Its three
** includes resolve to shim/linux/zlib.h and to tools/include's
** linux/string.h and linux/kernel.h. */
#ifndef ZT_KERNEL_ZUTIL_H
#error "ZT_KERNEL_ZUTIL_H is not defined: build through the module Makefile"
#endif
#include ZT_KERNEL_ZUTIL_H
