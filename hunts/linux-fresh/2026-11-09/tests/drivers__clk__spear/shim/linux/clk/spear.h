/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/clk/spear.h>: plain prototypes (the real header turns
** them into static inline stubs without the CONFIG_ symbols). */
#ifndef SHIM_LINUX_CLK_SPEAR_H
#define SHIM_LINUX_CLK_SPEAR_H
void spear6xx_clk_init (void *misc_base);
void spear1310_clk_init (void *misc_base, void *ras_base);
void spear1340_clk_init (void *misc_base);
#endif
