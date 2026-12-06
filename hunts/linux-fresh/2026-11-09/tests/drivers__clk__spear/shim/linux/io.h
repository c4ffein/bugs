/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* MMIO on plain memory (the harness hands the init functions arrays). */
#ifndef SHIM_LINUX_IO_H
#define SHIM_LINUX_IO_H
#include "types.h"
#define readl_relaxed(a) (*(volatile u32 *) (a))
#define writel_relaxed(v, a) (*(volatile u32 *) (a) = (u32) (v))
#define readl(a) readl_relaxed (a)
#define writel(v, a) writel_relaxed (v, a)
#endif
