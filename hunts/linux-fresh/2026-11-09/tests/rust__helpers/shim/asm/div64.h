/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* <asm/div64.h>: the x86 one (an inline-asm mul_u64_add_u64_div_u64 that
** runs fine in userspace) unless the TU asks for the generic one, which is
** what a 64-bit arch without an override (arm64, riscv) compiles.
** The kernel files are reached through -iquote $(KERNEL). */
#ifdef KSHIM_GENERIC_DIV64
#include "include/asm-generic/div64.h"
#else
#include "arch/x86/include/asm/div64.h"
#endif
