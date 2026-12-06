/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/module.h>. */
#ifndef SHIM_LINUX_MODULE_H
#define SHIM_LINUX_MODULE_H
#include <linux/kernel.h>
#define EXPORT_SYMBOL(sym) extern __typeof__ (sym) sym
#define MODULE_LICENSE(s) extern int lz4_shim_modinfo
#define MODULE_DESCRIPTION(s) extern int lz4_shim_modinfo
#endif
