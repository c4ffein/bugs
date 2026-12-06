/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for <linux/kernel.h> as lib/lz4 uses it.
** assert(): lz4_decompress.c defines it to nothing unless already defined.  Here it is
** defined to record a violated internal invariant (lz4_shim_assert_hits, with the first
** failing line) so tests can check that no input breaks one.  Build with
** -DLZ4_SHIM_NO_ASSERT to get the kernel's no-op behaviour. */
#ifndef SHIM_LINUX_KERNEL_H
#define SHIM_LINUX_KERNEL_H
#include <linux/types.h>
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define __always_inline inline __attribute__ ((always_inline))
#define BUILD_BUG_ON(cond) ((void) sizeof (char[1 - 2 * !!(cond)]))
#define min(a, b) ({ __typeof__ (a) _ma = (a); __typeof__ (b) _mb = (b); _ma < _mb ? _ma : _mb; })
#define max(a, b) ({ __typeof__ (a) _ma = (a); __typeof__ (b) _mb = (b); _ma > _mb ? _ma : _mb; })
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN 1234
#endif
#ifndef LZ4_SHIM_NO_ASSERT
extern int lz4_shim_assert_hits;
extern int lz4_shim_assert_line;
#define assert(c) \
  ((void) ((c) || (lz4_shim_assert_line = lz4_shim_assert_line ? lz4_shim_assert_line : __LINE__, \
                   lz4_shim_assert_hits++)))
#endif
#endif
