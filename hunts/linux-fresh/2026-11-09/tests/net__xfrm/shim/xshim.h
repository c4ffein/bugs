/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Base of the net/xfrm shims (xfrm_replay.c, xfrm_algo.c, xfrm_hash.h).
** uapi types (__u32, __be32, ...) come from the system <linux/types.h>
** through the kernel's own uapi headers; this file adds the kernel-only
** names those .c files use.  <arpa/inet.h> comes first so glibc's
** <netinet/in.h> wins over <linux/in6.h> (libc-compat). */
#ifndef XSHIM_H
#define XSHIM_H

#include <arpa/inet.h>
#include <sys/socket.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <linux/types.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t  s32;
typedef int64_t  s64;

#define __force
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define fallthrough __attribute__ ((__fallthrough__))
#define IS_ENABLED(option) 0
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))

#define EXPORT_SYMBOL(sym)
#define EXPORT_SYMBOL_GPL(sym)
#define MODULE_LICENSE(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_AUTHOR(x)

void xshim_bug (const char *cond, const char *file, int line);
#define BUG_ON(cond) do { if (cond) xshim_bug (#cond, __FILE__, __LINE__); } while (0)
#define WARN_ON(cond) ({ int __xw = !!(cond); if (__xw) xshim_bug (#cond, __FILE__, __LINE__); __xw; })
#define in_softirq() 0

static inline u32 rol32 (u32 word, unsigned int shift)
{
  return (word << (shift & 31)) | (word >> ((-shift) & 31));
}
#define get_unaligned(ptr) \
  ({ __typeof__ (*(ptr)) __xv; memcpy (&__xv, (ptr), sizeof __xv); __xv; })

#endif
