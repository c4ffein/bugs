/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_CLKDEV_H
#define SHIM_LINUX_CLKDEV_H
#include "clk-provider.h"
int clk_register_clkdev (struct clk *clk, const char *con_id, const char *dev_fmt, ...);
#endif
