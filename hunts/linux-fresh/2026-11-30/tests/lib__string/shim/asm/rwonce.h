/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Modified for hegel-c (userspace property tests of lib/string.c), 2026-11-30:
 * reduced to read_word_at_a_time(), the one thing lib/string.c takes from
 * <asm/rwonce.h>.  The kernel's version (include/asm-generic/rwonce.h) is
 * __no_sanitize_or_inline and checks one byte with kasan_check_read(): the
 * load may run past the object on purpose.  Here that becomes "not
 * instrumented by ASan or UBSan, never inlined into instrumented code".
 * The attribute names are spelled with underscores because tools/include
 * defines `noinline` as a macro.
 *
 * SPDX-FileCopyrightText: the Linux kernel authors (include/asm-generic/rwonce.h)
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef HUNT_SHIM_ASM_RWONCE_H
#define HUNT_SHIM_ASM_RWONCE_H

static __attribute__ ((__noinline__, __no_sanitize_address__,
                       __no_sanitize_undefined__, __unused__))
unsigned long read_word_at_a_time (const void *addr)
{
  return *(const unsigned long *) addr;
}

#endif /* HUNT_SHIM_ASM_RWONCE_H */
