/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The real public header, from the kernel checkout (path passed by the
** Makefile as USBHS_PUBLIC_H); its own includes resolve to our shims. */
#include <kshim.h>
#include USBHS_PUBLIC_H
