/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* No include guard of our own: glibc's <errno.h> also reaches this file
** (bits/errno.h includes <linux/errno.h>), so forward to the system's
** uapi header and add the kernel-internal codes the driver uses. */
#include_next <linux/errno.h>
#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif
