/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <linux/minmax.h> is not in tools/include; tools/include/linux/kernel.h has
** the min() lib/string.c uses (one call, both operands unsigned long).
*/
#ifndef HUNT_SHIM_LINUX_MINMAX_H
#define HUNT_SHIM_LINUX_MINMAX_H

#include <linux/kernel.h>

#endif /* HUNT_SHIM_LINUX_MINMAX_H */
