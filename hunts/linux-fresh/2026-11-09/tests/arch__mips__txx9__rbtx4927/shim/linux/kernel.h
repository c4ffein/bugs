/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_KERNEL_H
#define SHIM_LINUX_KERNEL_H
#include <linux/types.h>
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
static int shim_pr_err_count;
#define pr_err(...) ((void) (shim_pr_err_count++))
#endif
