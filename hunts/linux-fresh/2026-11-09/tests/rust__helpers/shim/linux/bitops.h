/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/bitops.h>: word-level bit helpers on GCC builtins
** (the real header drags in the x86 asm bitops).  Not under test. */
#ifndef _LINUX_BITOPS_H
#define _LINUX_BITOPS_H

#define BIT(nr)            (1UL << (nr))
#define BIT_ULL(nr)        (1ULL << (nr))
#define BIT_MASK(nr)       (1UL << ((nr) % BITS_PER_LONG))
#define BIT_WORD(nr)       ((nr) / BITS_PER_LONG)
#define BITS_TO_LONGS(nr)  (((nr) + BITS_PER_LONG - 1) / BITS_PER_LONG)
#define BITS_TO_U64(nr)    (((nr) + 63) / 64)
#define BITS_TO_U32(nr)    (((nr) + 31) / 32)
#define BITS_TO_BYTES(nr)  (((nr) + 7) / 8)
#define GENMASK(h, l) \
  (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (BITS_PER_LONG - 1 - (h))))

static inline __attribute__ ((unused)) unsigned long __ffs (unsigned long w)
{ return (unsigned long) __builtin_ctzl (w); }
static inline __attribute__ ((unused)) unsigned long __fls (unsigned long w)
{ return (unsigned long) (BITS_PER_LONG - 1 - __builtin_clzl (w)); }
static inline __attribute__ ((unused)) unsigned long ffz (unsigned long w)
{ return (unsigned long) __builtin_ctzl (~w); }
static inline __attribute__ ((unused)) int fls (unsigned int x)
{ return x ? 32 - __builtin_clz (x) : 0; }
static inline __attribute__ ((unused)) int fls64 (u64 x)
{ return x ? 64 - __builtin_clzll (x) : 0; }
#define hweight_long(w) ((unsigned long) __builtin_popcountl (w))
#define hweight64(w)    ((unsigned int) __builtin_popcountll (w))
#define hweight32(w)    ((unsigned int) __builtin_popcount (w))

#endif
