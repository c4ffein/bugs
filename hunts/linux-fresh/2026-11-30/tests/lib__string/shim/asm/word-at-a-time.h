/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** <asm/word-at-a-time.h>: forwards to the kernel's own header, by path
** (KSRC_WAAT_* come from the Makefile), nothing is copied.
**
**   HUNT_CONFIG 1, 2: include/asm-generic/word-at-a-time.h, what an
**                     architecture without its own header gets.
**   HUNT_CONFIG 3:    arch/x86/include/asm/word-at-a-time.h.  Its
**                     load_unaligned_zeropad() is one `mov` plus an
**                     exception-table entry; userspace has no exception
**                     table, so the entry becomes an empty string and the
**                     load is the plain unaligned load the kernel performs
**                     whenever the next page is mapped.  The tests of this
**                     configuration keep 8 mapped bytes after every source
**                     string, so the fixup is never needed.
**
** glibc's <endian.h> defines __BIG_ENDIAN (as 4321) on every machine, and
** both the generic header and lib/string.c test `#ifdef __BIG_ENDIAN`: it
** must be gone before either is read, or a little-endian build compiles the
** big-endian code.  common.h includes every libc header before this point.
*/
#ifndef HUNT_SHIM_ASM_WORD_AT_A_TIME_H
#define HUNT_SHIM_ASM_WORD_AT_A_TIME_H

#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "this module is written for a little-endian build"
#endif
#undef __BIG_ENDIAN

#if defined (HUNT_CONFIG) && HUNT_CONFIG == 3
# define _ASM_EXTABLE_TYPE(from, to, type) ""
# include KSRC_WAAT_X86_H
#else
# include KSRC_WAAT_GENERIC_H
#endif

#endif /* HUNT_SHIM_ASM_WORD_AT_A_TIME_H */
