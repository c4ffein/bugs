/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/module.h>: only what arch/riscv/errata/andes/errata.c uses. */
#ifndef SHIM_LINUX_MODULE_H
#define SHIM_LINUX_MODULE_H
#include <stdbool.h>
#include <linux/kconfig.h>      /* tools/include: IS_ENABLED() */
#define __init_or_module
#define BUILD_BUG_ON(cond) _Static_assert (!(cond), "BUILD_BUG_ON: " #cond)
#endif
