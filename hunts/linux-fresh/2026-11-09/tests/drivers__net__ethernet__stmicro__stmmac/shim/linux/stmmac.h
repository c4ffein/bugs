/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/stmmac.h>: the base shim, then the REAL platform-data
** header from the kernel checkout (its path comes from the Makefile as
** KLINUX_STMMAC_H), so struct plat_stmmacenet_data, MTL_* and STMMAC_FLAG_*
** are exactly upstream's. */
#ifndef KSHIM_LINUX_STMMAC_H
#define KSHIM_LINUX_STMMAC_H
#include <kshim.h>
#include KLINUX_STMMAC_H
#endif
