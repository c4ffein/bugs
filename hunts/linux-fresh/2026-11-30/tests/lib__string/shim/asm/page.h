/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <asm/page.h>: lib/string.c only needs PAGE_SIZE, and only in
** the CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS && !CONFIG_DCACHE_WORD_ACCESS
** variant of sized_strscpy().  4 KiB pages, as on x86-64.  A host with
** larger pages keeps the guard-page tests valid: a read that never crosses
** a 4 KiB boundary never crosses a larger one either.
*/
#ifndef HUNT_SHIM_ASM_PAGE_H
#define HUNT_SHIM_ASM_PAGE_H

#ifndef PAGE_SHIFT
#define PAGE_SHIFT 12
#endif
#ifndef PAGE_SIZE
#define PAGE_SIZE (1UL << PAGE_SHIFT)
#endif

#endif /* HUNT_SHIM_ASM_PAGE_H */
