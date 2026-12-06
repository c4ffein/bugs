/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ioctl numbers are never used by the tests: any constant will do. */
#ifndef KSHIM_LINUX_IOCTL_H
#define KSHIM_LINUX_IOCTL_H
#define _IOC(dir, type, nr, size) ((((unsigned) (type)) << 8) | (unsigned) (nr))
#define _IO(type, nr)             _IOC (0, type, nr, 0)
#define _IOR(type, nr, sz)        _IOC (2, type, nr, sizeof (sz))
#define _IOW(type, nr, sz)        _IOC (1, type, nr, sizeof (sz))
#define _IOWR(type, nr, sz)       _IOC (3, type, nr, sizeof (sz))
#endif
