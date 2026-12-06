/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for the kernel's <linux/types.h>, which x86/xor-avx512.c includes
** for u8: that is in xor_x86_shim.h.
**
** This file shadows the system's UAPI <linux/types.h> for the one test that
** has shim-x86/ on its include path, so it first hands over to that header
** (libc headers that include <linux/types.h> expect its __u32 and friends). */
#ifndef XOR_X86_SHIM_LINUX_TYPES_H
#define XOR_X86_SHIM_LINUX_TYPES_H
#include_next <linux/types.h>
#include <xor_x86_shim.h>
#endif
