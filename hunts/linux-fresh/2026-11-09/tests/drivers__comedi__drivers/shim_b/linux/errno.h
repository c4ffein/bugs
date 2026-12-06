/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* stand-in for <linux/errno.h>: glibc's <errno.h> also reaches this file,
** so it only forwards to the system header and adds the kernel-internal
** codes the drivers use. */
#include_next <linux/errno.h>
#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif
