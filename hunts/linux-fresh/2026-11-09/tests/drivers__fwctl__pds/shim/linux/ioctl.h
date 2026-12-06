/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/ioctl.h>: only the _IO family the uapi headers use. */
#ifndef KSHIM_IOCTL_H
#define KSHIM_IOCTL_H
#include <kshim_base.h>
#define _IO(type, nr)         ((((unsigned) (type)) << 8) | (unsigned) (nr))
#define _IOR(type, nr, sz)    _IO (type, nr)
#define _IOW(type, nr, sz)    _IO (type, nr)
#define _IOWR(type, nr, sz)   _IO (type, nr)
#endif
