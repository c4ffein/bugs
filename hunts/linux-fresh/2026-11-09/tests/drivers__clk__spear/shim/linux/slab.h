/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_SLAB_H
#define SHIM_LINUX_SLAB_H
#include "types.h"
#define kzalloc_obj(obj, ...) calloc (1, sizeof (obj))
#define kfree(p) free (p)
#endif
