/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <linux/ucs2_string.h> for the userspace build of lib/ucs2_string.c.
**
** No kernel text here: this forwards to the kernel's own
** include/linux/ucs2_string.h, by the absolute path the Makefile passes as
** KERNEL_UCS2_STRING_H, so the tests see the real prototypes and the real
** inline ucs2_as_utf8().  The real $(KERNEL)/include is not on the include
** path; that header only asks for <linux/types.h> and <linux/stddef.h>, both
** served by $(KERNEL)/tools/include.
*/
#ifndef HEGEL_SHIM_LINUX_UCS2_STRING_H
#define HEGEL_SHIM_LINUX_UCS2_STRING_H

/* ssize_t: the kernel's <linux/types.h> declares it, tools/include's does
** not.  The same type on x86-64 (long). */
#include <sys/types.h>

#ifndef KERNEL_UCS2_STRING_H
#error "KERNEL_UCS2_STRING_H is not defined: build through this directory's Makefile"
#endif
#include KERNEL_UCS2_STRING_H

#endif /* HEGEL_SHIM_LINUX_UCS2_STRING_H */
