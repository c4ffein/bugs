/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/module.h>: module metadata expands to nothing. */
#ifndef KSHIM_MODULE_H
#define KSHIM_MODULE_H
#include <kshim_base.h>
#define MODULE_DEVICE_TABLE(type, name)  extern int kshim_mdt_##name
#define MODULE_IMPORT_NS(ns)             extern int kshim_import_ns
#define MODULE_DESCRIPTION(s)            extern int kshim_module_desc
#define MODULE_AUTHOR(s)                 extern int kshim_module_author
#define MODULE_LICENSE(s)                extern int kshim_module_license
#define EXPORT_SYMBOL(s)                 extern int kshim_export_##s
#define EXPORT_SYMBOL_GPL(s)             extern int kshim_export_##s
#endif
