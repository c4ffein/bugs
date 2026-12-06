/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <linux/module.h> for the userspace build of lib/ucs2_string.c.
**
** tools/include/linux/module.h exists but defines none of what the file
** uses, so this stands in for it.  In the kernel, module.h is also where
** lib/ucs2_string.c gets E2BIG and SSIZE_MAX from (indirectly); here they
** come from libc, with the kernel's values: E2BIG is 7 on Linux in both, and
** SSIZE_MAX is LONG_MAX, which is the kernel's (ssize_t)(SIZE_MAX >> 1) on a
** 64-bit build.
*/
#ifndef HEGEL_SHIM_LINUX_MODULE_H
#define HEGEL_SHIM_LINUX_MODULE_H

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <sys/types.h>

#ifndef SSIZE_MAX
#define SSIZE_MAX ((ssize_t) (SIZE_MAX >> 1))
#endif

/* Symbol export and module metadata mean nothing in a test binary.  Each
** use leaves a lone ';' at file scope, which GNU C accepts. */
#define EXPORT_SYMBOL(sym)
#define MODULE_DESCRIPTION(text)
#define MODULE_LICENSE(text)

#endif /* HEGEL_SHIM_LINUX_MODULE_H */
