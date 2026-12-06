/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** What lib/raid/xor/x86/{xor_arch.h,xor-avx.c,xor-avx512.c,xor-sse.c} need
** on top of shim/xor_shim.h.  This directory is on the include path of
** test_x86_gen_matches_reference only (see the Makefile), so the other
** tests never see its <linux/types.h> and <linux/compiler.h>.
**
**   - boot_cpu_has (): the CPU the kernel believes it runs on is a table
**     the test fills in (a real CPU with AVX can pretend to be SSE-only,
**     never the reverse: the test checks the host before running SIMD it
**     may not have).
**   - kernel_fpu_begin / _end: a depth counter; userspace may use SIMD
**     registers freely, and they are caller-saved in the x86-64 ABI.
**   - IS_ENABLED: plain value of the option macro (only CONFIG_X86_64, which
**     the test defines as 1, is asked about).
*/
#ifndef XOR_X86_SHIM_H
#define XOR_X86_SHIM_H

#include <stdint.h>

#include <xor_shim.h>

typedef unsigned char u8;

#ifndef __always_inline
#define __always_inline inline __attribute__ ((__always_inline__))
#endif

#define IS_ENABLED(option) (option)

/* ---- CPU features ---- */

enum {
  X86_FEATURE_MMX,
  X86_FEATURE_XMM,
  X86_FEATURE_AVX,
  X86_FEATURE_AVX512F,
  X86_FEATURE_PREFER_YMM,
  XOR_TEST_NR_X86_FEATURES
};

static int xor_test_cpu_has[XOR_TEST_NR_X86_FEATURES];

#define boot_cpu_has(bit) (xor_test_cpu_has[(bit)] != 0)

/* ---- kernel-mode FPU sections ---- */

static int           xor_test_fpu_depth __attribute__ ((unused));
static unsigned long xor_test_fpu_sections __attribute__ ((unused));

#define kernel_fpu_begin() ((void) (++xor_test_fpu_depth, ++xor_test_fpu_sections))
#define kernel_fpu_end()   ((void) --xor_test_fpu_depth)

#endif /* XOR_X86_SHIM_H */
