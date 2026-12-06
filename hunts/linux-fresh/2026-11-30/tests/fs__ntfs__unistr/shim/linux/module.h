/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/module.h>, for fs/nls/nls_base.c built in userspace.
** It shadows tools/include/linux/module.h (which has none of these).
**
** Module metadata and symbol exports mean nothing here.  Each macro expands
** to a forward declaration of one dummy struct, so the `;` that follows it
** at file scope ends a declaration instead of standing alone.
*/
#ifndef HUNT_SHIM_LINUX_MODULE_H
#define HUNT_SHIM_LINUX_MODULE_H

#include <stdbool.h>
#include <linux/export.h>       /* tools/include: defines EXPORT_SYMBOL as empty */

struct module;

#undef EXPORT_SYMBOL
#undef EXPORT_SYMBOL_GPL
#define EXPORT_SYMBOL(sym)      struct hunt_shim_eat_semicolon
#define EXPORT_SYMBOL_GPL(sym)  struct hunt_shim_eat_semicolon
#define MODULE_DESCRIPTION(x)   struct hunt_shim_eat_semicolon
#define MODULE_LICENSE(x)       struct hunt_shim_eat_semicolon
#define MODULE_ALIAS(x)         struct hunt_shim_eat_semicolon

#define THIS_MODULE ((struct module *) 0)

/* A module reference always succeeds: nothing is ever unloaded here. */
static inline bool try_module_get (struct module *m)
{
  (void) m;
  return true;
}

static inline void module_put (struct module *m)
{
  (void) m;
}

#endif /* HUNT_SHIM_LINUX_MODULE_H */
