/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* H10.a shim: glibc's <bits/errno.h> includes <linux/errno.h>, so this one
** must stay the system header (EINVAL, ENODATA, ...). */
#include_next <linux/errno.h>
