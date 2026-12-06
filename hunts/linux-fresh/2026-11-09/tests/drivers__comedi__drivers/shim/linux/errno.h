/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: kernel errno values (not <errno.h>: glibc would come back here). */
#ifndef SHIM_LINUX_ERRNO_H
#define SHIM_LINUX_ERRNO_H
#define EIO        5
#define ENXIO      6
#define EAGAIN    11
#define ENOMEM    12
#define EFAULT    14
#define EBUSY     16
#define ENODEV    19
#define EINVAL    22
#define ERANGE    34
#define ETIMEDOUT 110
#endif
