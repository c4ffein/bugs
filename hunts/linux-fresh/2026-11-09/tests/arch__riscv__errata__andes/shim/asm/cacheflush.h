/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for arch/riscv/include/asm/cacheflush.h: the two symbols errata.c
** touches; the test harness defines them (recording calls). */
#ifndef SHIM_ASM_CACHEFLUSH_H
#define SHIM_ASM_CACHEFLUSH_H
extern unsigned int riscv_cbom_block_size;
void riscv_noncoherent_supported (void);
#endif
