/* SPDX-License-Identifier: GPL-2.0 */
/*
** Modified for hegel-c (2026-11-30): not the kernel's <linux/blkdev.h>.  A
** userspace stand-in reduced to what block/partitions/check.h and amiga.c
** take from it and from the headers it pulls in:
**   - sector_t (include/linux/types.h), SECTOR_SHIFT / SECTOR_SIZE
**     (include/linux/blk_types.h);
**   - DISK_MAX_PARTS, DISK_NAME_LEN, BDEVNAME_SIZE, struct
**     partition_meta_info and the disk_name member of struct gendisk
**     (include/linux/blkdev.h), UUID_STRING_LEN (include/linux/uuid.h);
**   - be32_to_cpu / cpu_to_be32 for a little-endian host, pr_err / pr_warn
**     routed to the harness's log (common.h), UINT_MAX.
** struct gendisk has only the member amiga.c reads; the disk's contents and
** capacity live in the harness, behind read_part_sector().
** SPDX-FileCopyrightText: Linux kernel authors (include/linux/blkdev.h,
**   include/linux/blk_types.h, include/linux/types.h, include/linux/uuid.h)
** SPDX-FileCopyrightText: 2026 c4ffein
*/
#ifndef HUNT_SHIM_LINUX_BLKDEV_H
#define HUNT_SHIM_LINUX_BLKDEV_H

#include <limits.h>
#include <linux/types.h>

#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "this shim's be32_to_cpu() assumes a little-endian host"
#endif

typedef u64 sector_t;

#ifndef SECTOR_SHIFT
#define SECTOR_SHIFT 9
#endif
#ifndef SECTOR_SIZE
#define SECTOR_SIZE (1 << SECTOR_SHIFT)
#endif

#define DISK_MAX_PARTS			256
#define DISK_NAME_LEN			32
#define BDEVNAME_SIZE			32

#define UUID_STRING_LEN			36
#define PARTITION_META_INFO_VOLNAMELTH	64
#define PARTITION_META_INFO_UUIDLTH	(UUID_STRING_LEN + 1)

struct partition_meta_info {
	char uuid[PARTITION_META_INFO_UUIDLTH];
	u8 volname[PARTITION_META_INFO_VOLNAMELTH];
};

struct gendisk {
	char disk_name[DISK_NAME_LEN];
};

#ifndef be32_to_cpu
#define be32_to_cpu(x)	((__u32)__builtin_bswap32((__u32)(x)))
#endif
#ifndef cpu_to_be32
#define cpu_to_be32(x)	((__be32)__builtin_bswap32((__u32)(x)))
#endif

/* Every message amiga.c prints is formatted and kept by the harness. */
int hunt_printk(const char *fmt, ...);

#ifndef pr_fmt
#define pr_fmt(fmt) fmt
#endif
#define pr_err(fmt, ...)	hunt_printk(pr_fmt(fmt), ##__VA_ARGS__)
#define pr_warn(fmt, ...)	hunt_printk(pr_fmt(fmt), ##__VA_ARGS__)

#endif
