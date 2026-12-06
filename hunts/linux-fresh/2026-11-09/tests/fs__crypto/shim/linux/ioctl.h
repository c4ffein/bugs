/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef KSHIM_IOCTL_H
#define KSHIM_IOCTL_H
/* ioctl numbers are never used by the harness; keep them distinct constants */
#define _IO(t, n) (((t) << 8) | (n))
#define _IOR(t, n, s) _IO(t, n)
#define _IOW(t, n, s) _IO(t, n)
#define _IOWR(t, n, s) _IO(t, n)
#endif
