/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* kbits.h — the kernel primitives rtl8188ee/trx.h needs to compile in
** userspace: fixed-width types, __le32 with explicit little-endian
** conversion, GENMASK/BIT, and the bitfield accessors le32p_replace_bits
** and le32_get_bits.
**
** The bitfield helpers are faithful re-implementations of
** <linux/bitfield.h> (replace the masked bits in a little-endian word;
** extract and right-shift them), used here as trusted primitives so the
** test exercises trx.h's own masks, which are the code under test.  They
** are deliberately byte-order-correct: the word is materialised to LE bytes
** so a wrong-endian definition in trx.h would show. */
#ifndef KBITS_H
#define KBITS_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;

/* __le32 is a distinct storage type holding little-endian bytes. */
typedef struct { u8 b[4]; } __le32;

static inline u32 le32_to_cpu (__le32 v)
{
  return (u32) v.b[0] | ((u32) v.b[1] << 8) | ((u32) v.b[2] << 16) | ((u32) v.b[3] << 24);
}
static inline __le32 cpu_to_le32 (u32 x)
{
  __le32 v;
  v.b[0] = (u8) x;
  v.b[1] = (u8) (x >> 8);
  v.b[2] = (u8) (x >> 16);
  v.b[3] = (u8) (x >> 24);
  return v;
}

#define BIT(n)            (1UL << (n))
#define GENMASK(h, l)     (((~0UL) << (l)) & (~0UL >> (sizeof(long) * 8 - 1 - (h))))

static inline unsigned kbits_shift (unsigned long mask)
{
  unsigned s = 0;
  if (!mask)
    return 0;
  while (!(mask & 1)) {
    mask >>= 1;
    s++;
  }
  return s;
}

/* *p := (*p & ~mask) | ((val << shift(mask)) & mask), on a LE word. */
static inline void le32p_replace_bits (__le32 *p, u32 val, unsigned long mask)
{
  u32 w = le32_to_cpu (*p);
  w = (w & ~(u32) mask) | (((u32) val << kbits_shift (mask)) & (u32) mask);
  *p = cpu_to_le32 (w);
}
static inline u32 le32_get_bits_val (__le32 v, unsigned long mask)
{
  return (le32_to_cpu (v) & (u32) mask) >> kbits_shift (mask);
}
#define le32_get_bits(v, mask) le32_get_bits_val ((v), (mask))

#endif /* KBITS_H */
