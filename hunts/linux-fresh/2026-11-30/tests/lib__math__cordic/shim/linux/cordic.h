/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <linux/cordic.h> for the userspace build: forwards to the kernel's own
** include/linux/cordic.h (the real include/ is not on the include path, see
** the Makefile).  That header is self-contained: it needs only
** <linux/types.h>, which tools/include provides.  No kernel text here.
*/
#ifndef KERNEL_CORDIC_H
#error "KERNEL_CORDIC_H is not set: build with this module's Makefile"
#endif

#include KERNEL_CORDIC_H
