/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* <linux/ceph/ceph_debug.h>: dout () prints nothing and evaluates nothing. */
#ifndef SHIM_CEPH_DEBUG_H
#define SHIM_CEPH_DEBUG_H

#include "kshim.h"

#define dout(...) do { } while (0)

#endif
