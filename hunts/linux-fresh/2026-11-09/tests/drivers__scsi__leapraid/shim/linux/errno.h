/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* glibc's <errno.h> includes <linux/errno.h>: hand it the system one (E* values)
** and add nothing else here, or the include chain loops. */
#include_next <linux/errno.h>
