/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* <linux/ceph/messenger.h>: net/ceph/decode.c includes it for ceph_pr_addr (),
** which it only calls inside dout () — and dout () evaluates nothing here. */
#ifndef SHIM_CEPH_MESSENGER_H
#define SHIM_CEPH_MESSENGER_H

#include "kshim.h"

#endif
