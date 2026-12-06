/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/unaligned.h>: memcpy-based accessors (x86-64 host). */
#ifndef SHIM_LINUX_UNALIGNED_H
#define SHIM_LINUX_UNALIGNED_H
#include <string.h>
#include <linux/types.h>
#define get_unaligned(ptr) \
  ({ __typeof__ (*(ptr)) _gu_v; memcpy (&_gu_v, (ptr), sizeof _gu_v); _gu_v; })
#define put_unaligned(val, ptr) \
  do { __typeof__ (*(ptr)) _pu_v = (val); memcpy ((ptr), &_pu_v, sizeof _pu_v); } while (0)
static inline u16
get_unaligned_le16 (const void *p)
{
  const u8 *b = p;
  return (u16) (b[0] | (b[1] << 8));
}
static inline void
put_unaligned_le16 (u16 v, void *p)
{
  u8 *b = p;
  b[0] = (u8) v;
  b[1] = (u8) (v >> 8);
}
#endif
