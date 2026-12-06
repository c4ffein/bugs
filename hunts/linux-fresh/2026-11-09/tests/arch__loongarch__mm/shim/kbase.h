/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for the kernel basics that arch/loongarch/mm
** needs.  Every header the kernel files include from shim/ is empty; the
** definitions live here and in the prelude_*.h headers, which each test
** includes before #include-ing the kernel .c. */
#ifndef H26_LA_KBASE_H
#define H26_LA_KBASE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "hegel_c.h"

#define CONFIG_64BIT 1
#define CONFIG_PAGE_SIZE_16KB 1

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef long long s64;
typedef u64 phys_addr_t;

#define BIT(n)            (1UL << (n))
#define BIT_ULL(n)        (1ULL << (n))
#define GENMASK(h, l)     (((~0UL) << (l)) & (~0UL >> (63 - (h))))
#define GENMASK_ULL(h, l) (((~0ULL) << (l)) & (~0ULL >> (63 - (h))))
#define FIELD_GET(mask, reg) \
  ((typeof (mask)) (((reg) & (mask)) >> __builtin_ctzll (mask)))
#define _ULCAST_          (unsigned long)
#define _CONST64_(x)      (x##ULL)
#define _AC(x, y)         (x##y)
#define DMW_PABITS        48

#define likely(x)         __builtin_expect (!!(x), 1)
#define unlikely(x)       __builtin_expect (!!(x), 0)
#define __aligned(x)      __attribute__ ((aligned (x)))
#define __always_inline   inline __attribute__ ((always_inline))
#define __weak            __attribute__ ((weak))
#define __visible
#define asmlinkage
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define SMP_CACHE_BYTES   64

#define PAGE_SHIFT        14
#define PAGE_SIZE         (1UL << PAGE_SHIFT)
#define PAGE_MASK         (~(PAGE_SIZE - 1))
#define PAGE_ALIGN(a)     (((a) + PAGE_SIZE - 1) & PAGE_MASK)
#define PFN_DOWN(x)       ((x) >> PAGE_SHIFT)
#define THREAD_SIZE       (16UL * 1024)

/* BUG() on a path valid input reaches is a finding: fail the case. */
#define BUG()     do { hegel_fail ("BUG() reached"); abort (); } while (0)
#define BUG_ON(c) do { if (c) BUG (); } while (0)

#endif
