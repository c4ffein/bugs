/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/module.h>, ahead of tools/include's on the path (that
** one has no MODULE_* macros).  Module boilerplate becomes declarations
** with no effect; the init and exit functions stay reachable so they are
** still compiled. */
#ifndef HEGEL_CMAC_MODULE_H
#define HEGEL_CMAC_MODULE_H

struct module;

#ifndef __init
# define __init
#endif
#ifndef __exit
# define __exit
#endif

#define THIS_MODULE ((struct module *) 0)

#define module_init(fn) \
  static int (*const hegel__initcall_##fn) (void) __attribute__ ((unused)) = fn
#define module_exit(fn) \
  static void (*const hegel__exitcall_##fn) (void) __attribute__ ((unused)) = fn

/* Each use is followed by a semicolon in the kernel source: a repeated
** forward declaration is a valid file-scope declaration with no effect. */
#define MODULE_LICENSE(x)       struct hegel__module_info
#define MODULE_DESCRIPTION(x)   struct hegel__module_info
#define MODULE_ALIAS_CRYPTO(x)  struct hegel__module_info
#define MODULE_IMPORT_NS(x)     struct hegel__module_info

#endif /* HEGEL_CMAC_MODULE_H */
