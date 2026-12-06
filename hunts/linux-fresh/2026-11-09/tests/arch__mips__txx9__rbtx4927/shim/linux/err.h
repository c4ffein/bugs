/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_ERR_H
#define SHIM_LINUX_ERR_H
#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long) (x) >= (unsigned long) -MAX_ERRNO)
#define IS_ERR(p)  IS_ERR_VALUE ((unsigned long) (const void *) (p))
#define ERR_PTR(e) ((void *) (long) (e))
#endif
