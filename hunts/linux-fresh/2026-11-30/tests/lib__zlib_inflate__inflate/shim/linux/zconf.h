/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* <linux/zconf.h> for the userspace build: the kernel's own header, included
** by absolute path (ZT_KERNEL_ZCONF_H comes from the Makefile). */
#ifndef ZT_KERNEL_ZCONF_H
#error "ZT_KERNEL_ZCONF_H is not defined: build through the module Makefile"
#endif
#include ZT_KERNEL_ZCONF_H
