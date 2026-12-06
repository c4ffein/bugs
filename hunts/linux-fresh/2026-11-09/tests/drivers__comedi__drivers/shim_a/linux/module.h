/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* H10.a shim: module boilerplate.  module_init(fn) defines
** nir_module_init() so a test can run the real init (which sorts every
** listed device table). */
#ifndef NIR_SHIM_LINUX_MODULE_H
#define NIR_SHIM_LINUX_MODULE_H
#include <string.h>
#include <stdlib.h>
#include <linux/types.h>
#define EXPORT_SYMBOL_GPL(sym) extern int nir_shim_export_dummy
#define EXPORT_SYMBOL(sym)     extern int nir_shim_export_dummy
#define MODULE_AUTHOR(x)       extern int nir_shim_module_dummy
#define MODULE_DESCRIPTION(x)  extern int nir_shim_module_dummy
#define MODULE_LICENSE(x)      extern int nir_shim_module_dummy
#define __init
#define __exit
#define module_init(fn) int nir_module_init (void) { return fn (); }
#define module_exit(fn) void nir_module_exit (void) { fn (); }
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#endif
int nir_module_init (void);
void nir_module_exit (void);
#endif
