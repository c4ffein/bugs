/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/module.h>, for lib/math/cordic.c built in userspace.
** tools/include/linux/module.h has neither EXPORT_SYMBOL nor the MODULE_*
** tags the file uses (cordic.c:88-92), so this one comes first on the
** include path.  All four are metadata for the module loader: they expand
** to a declaration that does nothing, which also swallows the `;` that
** follows each use at file scope.
*/
#ifndef FRESH_HUNT_SHIM_LINUX_MODULE_H
#define FRESH_HUNT_SHIM_LINUX_MODULE_H

#define FRESH_HUNT_SHIM_NOTHING  extern int fresh_hunt_shim_module_nothing

#define EXPORT_SYMBOL(sym)       FRESH_HUNT_SHIM_NOTHING
#define EXPORT_SYMBOL_GPL(sym)   FRESH_HUNT_SHIM_NOTHING
#define MODULE_DESCRIPTION(text) FRESH_HUNT_SHIM_NOTHING
#define MODULE_AUTHOR(text)      FRESH_HUNT_SHIM_NOTHING
#define MODULE_LICENSE(text)     FRESH_HUNT_SHIM_NOTHING

#endif /* FRESH_HUNT_SHIM_LINUX_MODULE_H */
