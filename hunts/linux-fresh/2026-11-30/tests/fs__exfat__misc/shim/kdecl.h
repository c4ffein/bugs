/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Modified for hegel-c (2026-11-30): minimal userspace excerpts of
 * declarations from Linux v7.4-rc2, only what fs/exfat/misc.c,
 * fs/exfat/exfat_fs.h, fs/exfat/exfat_raw.h and kernel/time/timeconv.c
 * need to compile in userspace.  Taken from include/linux/time.h,
 * include/linux/time64.h, include/linux/printk.h, include/linux/math.h,
 * include/linux/math64.h, include/linux/wordpart.h and
 * include/linux/container_of.h; `struct tm` is renamed (see below).
 * SPDX-FileCopyrightText: Linux kernel contributors (the headers named above)
 * SPDX-FileCopyrightText: 2026 c4ffein (this excerpt and its modifications)
 */
#ifndef FS_EXFAT_MISC_KDECL_H
#define FS_EXFAT_MISC_KDECL_H

/* Included from kshim.h only, after the libc headers and <linux/types.h>. */

#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "this shim assumes a little-endian build (le16_to_cpu is the identity)"
#endif

/* ---- include/linux/time64.h ---- */
typedef __s64 time64_t;

struct timespec64 {
	time64_t	tv_sec;			/* seconds */
	long		tv_nsec;		/* nanoseconds */
};

#define NSEC_PER_MSEC	1000000L

/* ---- include/linux/time.h ----
 * The kernel has its own `struct tm` (tm_year is a long, no tm_isdst...).
 * libc's <time.h> owns that tag in userspace, so the kernel one is spelled
 * kshim_tm and the identifier `tm` is renamed for everything compiled after
 * this point (the kernel sources and the tests; none of the tests uses
 * libc's struct tm).
 */
struct kshim_tm {
	int tm_sec;
	int tm_min;
	int tm_hour;
	int tm_mday;
	int tm_mon;
	long tm_year;
	int tm_wday;
	int tm_yday;
};
#define tm kshim_tm

void time64_to_tm(time64_t totalsecs, int offset, struct tm *result);
time64_t mktime64(const unsigned int year, const unsigned int mon,
		  const unsigned int day, const unsigned int hour,
		  const unsigned int min, const unsigned int sec);

/* ---- include/linux/printk.h ---- */
struct va_format {
	const char *fmt;
	va_list *va;
};

/* ---- include/linux/math.h ---- */
#define __round_mask(x, y) ((__typeof__(x))((y)-1))
#define round_down(x, y) ((x) & ~__round_mask(x, y))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))

/* ---- include/linux/wordpart.h ---- */
#define upper_32_bits(n) ((u32)(((n) >> 16) >> 16))
#define lower_32_bits(n) ((u32)((n) & 0xffffffff))

/* ---- include/linux/math64.h (the BITS_PER_LONG == 64 versions) ---- */
static inline s64 div_s64_rem(s64 dividend, s32 divisor, s32 *remainder)
{
	*remainder = dividend % divisor;
	return dividend / divisor;
}

static inline u64 div64_u64_rem(u64 dividend, u64 divisor, u64 *remainder)
{
	*remainder = dividend % divisor;
	return dividend / divisor;
}

/* ---- include/linux/container_of.h, minmax.h, compiler.h ---- */
#define container_of(ptr, type, member) \
	((type *)((char *)(ptr) - offsetof(type, member)))

#define min(x, y) ({				\
	__typeof__(x) _kshim_min1 = (x);	\
	__typeof__(y) _kshim_min2 = (y);	\
	_kshim_min1 < _kshim_min2 ? _kshim_min1 : _kshim_min2; })

#define likely(x)	__builtin_expect(!!(x), 1)
#define unlikely(x)	__builtin_expect(!!(x), 0)

#ifndef __packed
#define __packed	__attribute__((__packed__))
#endif
#ifndef __printf
#define __printf(a, b)	__attribute__((format(printf, a, b)))
#endif
#ifndef __cold
#define __cold
#endif

/* ---- byte order: little-endian host, so these are the identity ---- */
#define le16_to_cpu(x)	((__u16)(x))
#define cpu_to_le16(x)	((__le16)(x))

/* ---- constants ---- */
#define BITS_PER_BYTE	8
#define SECTOR_SIZE	512		/* include/linux/blk_types.h */
#define SB_RDONLY	(1UL << 0)	/* include/linux/fs/super_types.h, BIT(0) */

#endif /* FS_EXFAT_MISC_KDECL_H */
