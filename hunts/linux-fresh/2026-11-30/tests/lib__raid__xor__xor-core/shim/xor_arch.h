/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** The architecture hook.  With CONFIG_XOR_BLOCKS_ARCH set, xor-core.c
** includes "xor_arch.h" (in the kernel: lib/raid/xor/$SRCARCH/xor_arch.h,
** through -I$(src)/$(SRCARCH)) and expects it to define arch_xor_init (),
** which calls xor_register () and xor_force () for the templates the CPU
** supports.  Two architectures are on offer here:
**
**   XOR_TEST_X86_ARCH  the real x86 hook, read from the kernel checkout
**                      (-I$(KERNEL)/lib/raid/xor makes "x86/xor_arch.h"
**                      resolve to lib/raid/xor/x86/xor_arch.h);
**   otherwise          the test itself: arch_xor_init () replays the
**                      registrations and forcings the test case drew
**                      (xor_test_arch_init, common.h).
*/
#ifdef XOR_TEST_X86_ARCH
#include "x86/xor_arch.h"
#else
static inline void arch_xor_init (void)
{
  xor_test_arch_init ();
}
#endif
