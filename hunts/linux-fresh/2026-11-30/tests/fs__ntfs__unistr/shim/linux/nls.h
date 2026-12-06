/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <linux/nls.h>: forwards to the kernel's own include/linux/nls.h (found
** through `-idirafter $(KERNEL)` in the Makefile), which is self-contained
** apart from <linux/init.h> and the fixed-width types.
**
** One adjustment.  The kernel header says `typedef u16 wchar_t;`.  In
** userspace <stddef.h> has already made wchar_t a 32-bit int, and the two
** typedefs cannot live in one translation unit.  So every libc header the
** build needs is included first, with the C wchar_t, and from here on the
** NAME wchar_t is a macro for hunt_kernel_wchar_t, which the kernel header
** then defines as u16.  Kernel code compiled after this header (nls_base.c,
** fs/ntfs/unistr.c) gets the 16-bit type it was written for.
**
** Consequence: no libc header may be included for the first time after
** this one.  common.h includes everything the tests use before it.
*/
#ifndef HUNT_SHIM_LINUX_NLS_H
#define HUNT_SHIM_LINUX_NLS_H

#include <assert.h>
#include <byteswap.h>
#include <endian.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/spinlock.h>
#include <linux/init.h>

#define wchar_t hunt_kernel_wchar_t

#include <include/linux/nls.h>

#endif /* HUNT_SHIM_LINUX_NLS_H */
