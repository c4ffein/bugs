/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* MMIO accessors: defined by the test harness (ur_harness.h) over a fake
** register file that checks every access lands inside the window. */
#ifndef UR_SHIM_IO_H
#define UR_SHIM_IO_H
#include <linux/types.h>
u32 readl_relaxed (const volatile void __iomem *addr);
void writel_relaxed (u32 val, volatile void __iomem *addr);
#endif
