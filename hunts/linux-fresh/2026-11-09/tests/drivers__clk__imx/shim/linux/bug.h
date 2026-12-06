/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: WARN_ON counts (tests assert on shim_warn_count); BUG_ON aborts. */
#ifndef SHIM_LINUX_BUG_H
#define SHIM_LINUX_BUG_H
#include <stdlib.h>
static int shim_warn_count;
#define WARN_ON(c) ({ int __w = !!(c); if (__w) shim_warn_count++; __w; })
#define WARN(c, ...) WARN_ON (c)
#define BUG_ON(c) do { if (c) abort (); } while (0)
#endif
