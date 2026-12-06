/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Userspace stand-in for include/linux/count_zeros.h (Linux v7.4-rc2).
 *
 * Modified for hegel-c, 2026-11-30: the two functions keep their names,
 * signatures and results, but are written with compiler builtins instead of
 * fls64() / __ffs(), because <asm/bitops.h> does not exist in userspace; the
 * kernel-doc comments are not reproduced.  As in the original, an argument
 * of 0 gives BITS_PER_LONG (the builtins alone are undefined for 0).
 *
 * SPDX-FileCopyrightText: 2012 Red Hat, Inc.
 * SPDX-FileCopyrightText: 2026 c4ffein
 */
#ifndef _LINUX_BITOPS_COUNT_ZEROS_H_
#define _LINUX_BITOPS_COUNT_ZEROS_H_

static inline int count_leading_zeros(unsigned long x)
{
	return x ? __builtin_clzl(x) : (int)(8 * sizeof(x));
}

static inline int count_trailing_zeros(unsigned long x)
{
	return x ? __builtin_ctzl(x) : (int)(8 * sizeof(x));
}

#endif /* _LINUX_BITOPS_COUNT_ZEROS_H_ */
