/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/kmod.h>, for fs/nls/nls_base.c built in userspace.
** There is no module loader: try_then_request_module() is its first
** argument (what was found without loading anything).
*/
#ifndef HUNT_SHIM_LINUX_KMOD_H
#define HUNT_SHIM_LINUX_KMOD_H

#define try_then_request_module(x, mod...) (x)

#endif /* HUNT_SHIM_LINUX_KMOD_H */
