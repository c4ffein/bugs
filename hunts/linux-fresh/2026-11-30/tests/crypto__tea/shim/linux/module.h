/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/module.h> (the tools/include version has none of
** what a module source needs).
**
** module_init / module_exit keep the hooks reachable instead of dropping
** them: the test's main() calls hegel_shim_initcall () the way
** do_initcalls would, so the algorithms under test are the ones the module
** really registers, and hegel_shim_exitcall () at the end.
**
** The MODULE_* tags expand to a forward declaration, so the `;` that
** follows each of them in the kernel source closes a declaration instead
** of standing alone at file scope.
*/
#ifndef HEGEL_SHIM_LINUX_MODULE_H
#define HEGEL_SHIM_LINUX_MODULE_H

struct module;
struct hegel_shim_modinfo;

#define THIS_MODULE ((struct module *) 0)

#define MODULE_LICENSE(text)     struct hegel_shim_modinfo
#define MODULE_DESCRIPTION(text) struct hegel_shim_modinfo
#define MODULE_AUTHOR(text)      struct hegel_shim_modinfo

#define module_init(fn) static int  (*const hegel_shim_initcall) (void) = fn
#define module_exit(fn) static void (*const hegel_shim_exitcall) (void) = fn

#endif /* HEGEL_SHIM_LINUX_MODULE_H */
