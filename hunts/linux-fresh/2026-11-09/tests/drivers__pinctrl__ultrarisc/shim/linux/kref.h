/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef UR_SHIM_KREF_H
#define UR_SHIM_KREF_H
#include <linux/types.h>
struct kref { int refcount; };
#endif
