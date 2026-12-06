/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* <linux/ceph/types.h>: the real one also pulls in ceph_fs.h (the MDS
** protocol) and <linux/in.h>; osdmap.c and decode.h need only the messenger
** and RADOS wire types and the string hash, which are the kernel's own
** headers, forwarded. */
#ifndef SHIM_CEPH_TYPES_H
#define SHIM_CEPH_TYPES_H

#include "kshim.h"

#include <linux/ceph/msgr.h>
#include <linux/ceph/rados.h>
#include <linux/ceph/ceph_hash.h>

#endif
