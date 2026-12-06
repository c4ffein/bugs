/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for GCC's LoongArch intrinsics header, so the real
** asm/loongarch.h parses on x86.  Only __cpucfg is ever called (by
** cpu_cache_init through read_cpucfg); the tests define it.  The CSR/IOCSR
** ones are only referenced from unused static inlines. */
#ifndef H26_LARCHINTRIN_H
#define H26_LARCHINTRIN_H

unsigned int __cpucfg (unsigned int reg);
unsigned int __csrrd_w (unsigned int reg);
unsigned long __csrrd_d (unsigned int reg);
unsigned int __csrwr_w (unsigned int val, unsigned int reg);
unsigned long __csrwr_d (unsigned long val, unsigned int reg);
unsigned int __csrxchg_w (unsigned int val, unsigned int mask, unsigned int reg);
unsigned long __csrxchg_d (unsigned long val, unsigned long mask, unsigned int reg);
unsigned int __iocsrrd_w (unsigned int reg);
unsigned long __iocsrrd_d (unsigned int reg);
void __iocsrwr_w (unsigned int val, unsigned int reg);
void __iocsrwr_d (unsigned long val, unsigned int reg);

#endif
