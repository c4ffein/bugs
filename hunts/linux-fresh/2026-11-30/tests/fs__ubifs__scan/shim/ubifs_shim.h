/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * This file is part of UBIFS.
 *
 * Copyright (C) 2006-2008 Nokia Corporation
 *
 * Userspace stand-in for fs/ubifs/ubifs.h and fs/ubifs/debug.h of Linux
 * v7.4-rc2, for the hegel-c property tests of fs/ubifs/scan.c.
 *
 * Modified from the upstream headers: only the declarations that scan.c,
 * io.c and key.h use are kept.  struct ubifs_info, struct ubifs_wbuf and
 * struct ubifs_jhead are reduced to the fields those three files touch
 * (same names and types, not the same layout).  Locks, timers and kernel
 * messages become userspace no-ops; ubifs_assert () reports to the test.
 * ubifs_shim_init_ranges () restates the node length table that
 * fs/ubifs/super.c sets up in init_constants_early () and
 * init_constants_sb ().
 *
 * SPDX-FileCopyrightText: 2006-2008 Nokia Corporation
 * SPDX-FileCopyrightText: 2026 c4ffein
 *
 * The on-flash format (ubifs-media.h) and the key helpers (key.h) are NOT
 * restated here: they are included from the kernel checkout.
 */
#ifndef HUNT_UBIFS_SHIM_H
#define HUNT_UBIFS_SHIM_H

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>

/* tools/include: the kernel's own userspace versions */
#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/kernel.h>
#include <linux/align.h>
#include <linux/list.h>
#include <linux/err.h>

/* shim/linux: ours (allocator with accounting, CRC-32) */
#include <linux/slab.h>
#include <linux/crc32.h>

#ifndef __packed
#define __packed __attribute__((__packed__))
#endif

_Static_assert (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__,
		"these tests assume a little-endian host, as the brief does");

/* The on-flash format, straight from the kernel checkout. */
#include "ubifs-media.h"

/* ---- kernel services scan.c and io.c call, as userspace no-ops ---- */

typedef struct { int unused; } spinlock_t;
struct mutex { int locked; };

static inline void spin_lock_init(spinlock_t *lock) { }
static inline void spin_lock(spinlock_t *lock) { }
static inline void spin_unlock(spinlock_t *lock) { }
static inline void mutex_init(struct mutex *m) { m->locked = 0; }
static inline void mutex_lock_nested(struct mutex *m, int subclass) { m->locked = 1; }
static inline void mutex_unlock(struct mutex *m) { m->locked = 0; }
static inline int mutex_is_locked(struct mutex *m) { return m->locked; }

typedef long long ktime_t;
enum hrtimer_restart { HRTIMER_NORESTART, HRTIMER_RESTART };
enum hrtimer_mode { HRTIMER_MODE_ABS, HRTIMER_MODE_REL };
struct hrtimer {
	enum hrtimer_restart (*function)(struct hrtimer *);
	int active;
};

static inline void hrtimer_setup(struct hrtimer *timer,
				 enum hrtimer_restart (*function)(struct hrtimer *),
				 int clock_id, enum hrtimer_mode mode)
{
	timer->function = function;
	timer->active = 0;
}
static inline int hrtimer_active(const struct hrtimer *timer) { return timer->active; }
static inline int hrtimer_cancel(struct hrtimer *timer)
{
	int was = timer->active;

	timer->active = 0;
	return was;
}
static inline void hrtimer_start_range_ns(struct hrtimer *timer, ktime_t tim,
					  unsigned long long range_ns,
					  enum hrtimer_mode mode)
{
	timer->active = 1;
}
static inline ktime_t ms_to_ktime(unsigned long long ms) { return (ktime_t)ms * 1000000LL; }
static inline long long ktime_to_ns(ktime_t kt) { return kt; }
static inline unsigned long long div_u64(unsigned long long dividend, unsigned int divisor)
{
	return dividend / divisor;
}

#ifndef NSEC_PER_MSEC
#define NSEC_PER_MSEC 1000000L
#endif
#ifndef USEC_PER_SEC
#define USEC_PER_SEC 1000000L
#endif

static unsigned int dirty_writeback_interval = 5 * 100; /* centiseconds */

#define cond_resched() ((void)0)
#define dump_stack() ((void)0)

#ifndef KERN_DEBUG
#define KERN_DEBUG "7"
#endif
#define DUMP_PREFIX_OFFSET 2

/*
 * print_hex_dump() reads exactly @len bytes of @buf, as the kernel's does,
 * so that ASan sees a dump that runs past the buffer; it prints nothing.
 */
static unsigned long hunt_hex_dump_sink;
static inline void print_hex_dump(const char *level, const char *prefix_str,
				  int prefix_type, int rowsize, int groupsize,
				  const void *buf, size_t len, int ascii)
{
	const volatile unsigned char *p = buf;
	unsigned long sum = 0;
	size_t i;

	for (i = 0; i < len; i++)
		sum += p[i];
	hunt_hex_dump_sink += sum;
}

struct super_block { unsigned long s_flags; };
struct inode { unsigned long i_ino; };
#define SB_RDONLY 1UL

struct ubi_volume_desc;

/* key.h builds direntry keys from a struct fscrypt_name; scan.c never does */
struct fscrypt_str { unsigned char *name; uint32_t len; };
struct fscrypt_name { struct fscrypt_str disk_name; };
#define fname_name(p) ((const char *)(p)->disk_name.name)
#define fname_len(p) ((int)(p)->disk_name.len)

/* ---- from fs/ubifs/ubifs.h ---- */

#define SQNUM_WARN_WATERMARK 0xFFFFFFFF00000000ULL
#define SQNUM_WATERMARK      0xFFFFFFFFFF000000ULL

#define GCHD   UBIFS_GC_HEAD
#define BASEHD UBIFS_BASE_HEAD
#define DATAHD UBIFS_DATA_HEAD

/* key.h uses both: trun_key_init () and invalid_key_init () */
#define UBIFS_TRUN_KEY    UBIFS_KEY_TYPES_CNT
#define UBIFS_INVALID_KEY UBIFS_KEY_TYPES_CNT

/* 'ubifs_scan_a_node()' return values; > 0 is a number of padding bytes */
enum {
	SCANNED_GARBAGE        = 0,
	SCANNED_EMPTY_SPACE    = -1,
	SCANNED_A_NODE         = -2,
	SCANNED_A_CORRUPT_NODE = -3,
	SCANNED_A_BAD_PAD_NODE = -4,
};

union ubifs_key {
	uint8_t u8[UBIFS_SK_LEN];
	uint32_t u32[UBIFS_SK_LEN/4];
	uint64_t u64[UBIFS_SK_LEN/8];
	__le32 j32[UBIFS_SK_LEN/4];
};

struct ubifs_scan_node {
	struct list_head list;
	union ubifs_key key;
	unsigned long long sqnum;
	int type;
	int offs;
	int len;
	void *node;
};

struct ubifs_scan_leb {
	int lnum;
	int nodes_cnt;
	struct list_head nodes;
	int endpt;
	void *buf;
};

struct ubifs_info;

struct ubifs_wbuf {
	struct ubifs_info *c;
	void *buf;
	int lnum;
	int offs;
	int avail;
	int used;
	int size;
	int jhead;
	int (*sync_callback)(struct ubifs_info *c, int lnum, int free, int pad);
	struct mutex io_mutex;
	spinlock_t lock;
	struct hrtimer timer;
	unsigned int no_timer:1;
	unsigned int need_sync:1;
	int next_ino;
	ino_t *inodes;
};

struct ubifs_jhead {
	struct ubifs_wbuf wbuf;
};

struct ubifs_node_range {
	union {
		int len;
		int min_len;
	};
	int max_len;
};

struct ubifs_stats_info {
	unsigned int magic_errors;
	unsigned int node_errors;
	unsigned int crc_errors;
};

/* Only the fields scan.c, io.c and key.h use. */
struct ubifs_info {
	struct super_block *vfs_sb;

	unsigned long long max_sqnum;
	unsigned long long cmt_no;
	spinlock_t cnt_lock;

	int jhead_cnt;
	struct ubifs_jhead *jheads;

	unsigned int space_fixup:1;
	unsigned int no_chk_data_crc:1;
	unsigned int need_wbuf_sync:1;

	uint32_t (*key_hash)(const char *str, int len);
	int key_fmt;
	int key_len;
	int hash_len;
	int fanout;

	int min_io_size;
	int max_write_size;
	int max_write_shift;
	int leb_size;
	int leb_start;
	int leb_cnt;

	unsigned int ro_media:1;
	unsigned int ro_mount:1;
	unsigned int ro_error:1;

	struct ubifs_node_range ranges[UBIFS_NODE_TYPES_CNT];
	struct ubi_volume_desc *ubi;

	unsigned int mounting:1;
	unsigned int remounting_rw:1;
	unsigned int probing:1;

	struct ubifs_stats_info *stats;
};

/* ---- messages and assertions (fs/ubifs/debug.h, misc.c) ---- */

/* number of ubifs_err () messages the code under test wanted to print */
static long hunt_err_msgs;

/*
 * The arguments are type-checked and never evaluated: a message has no
 * effect on what the code computes.
 */
#define ubifs_err(c, fmt, ...) do {					\
	(void)(c);							\
	hunt_err_msgs++;						\
	if (0)								\
		printf(fmt, ##__VA_ARGS__);				\
} while (0)

#define ubifs_warn(c, fmt, ...) do {					\
	(void)(c);							\
	if (0)								\
		printf(fmt, ##__VA_ARGS__);				\
} while (0)

#define ubifs_errc(c, fmt, ...) do {					\
	if (!(c)->probing)						\
		ubifs_err(c, fmt, ##__VA_ARGS__);			\
} while (0)

#define ubifs_dbg_msg(type, fmt, ...) do {				\
	if (0)								\
		printf(fmt, ##__VA_ARGS__);				\
} while (0)

#define dbg_io(fmt, ...)    ubifs_dbg_msg("io", fmt, ##__VA_ARGS__)
#define dbg_scan(fmt, ...)  ubifs_dbg_msg("scan", fmt, ##__VA_ARGS__)

/*
 * A failed ubifs_assert () is a test failure: defined in common.h, it
 * reports the expression and its location through hegel_fail_with_origin ().
 */
static void hunt_assert_failed(const char *expr, const char *file, int line);

#define ubifs_assert(c, expr) do {					\
	if (unlikely(!(expr)))						\
		hunt_assert_failed(#expr, __FILE__, __LINE__);		\
} while (0)

static inline const char *dbg_ntype(int type) { return "node"; }
static inline const char *dbg_jhead(int jhead) { return "jhead"; }
static inline int dbg_is_tst_rcvry(const struct ubifs_info *c) { return 0; }
static inline int dbg_leb_write(struct ubifs_info *c, int lnum, const void *buf,
				int offs, int len) { return 0; }
static inline int dbg_leb_change(struct ubifs_info *c, int lnum, const void *buf,
				 int len) { return 0; }
static inline int dbg_leb_unmap(struct ubifs_info *c, int lnum) { return 0; }
static inline int dbg_leb_map(struct ubifs_info *c, int lnum) { return 0; }

/*
 * ubifs_dump_node () and ubifs_dump_leb () only print in the kernel.  The
 * stand-ins read nothing, so they can never be the reason a test is red.
 */
static long hunt_node_dumps;
static inline void ubifs_dump_node(const struct ubifs_info *c, const void *node,
				   int node_len)
{
	hunt_node_dumps++;
}
static inline void ubifs_dump_leb(const struct ubifs_info *c, int lnum) { }

/* no authentication (CONFIG_UBIFS_FS_AUTHENTICATION off): nothing to insert */
static inline int ubifs_node_insert_hmac(const struct ubifs_info *c, void *buf,
					 int len, int ofs_hmac)
{
	return 0;
}
static inline void ubifs_wake_up_bgt(struct ubifs_info *c) { }

/* ---- prototypes for what scan.c and io.c call before defining it ---- */

void ubifs_crc_node(void *node, int len);
int ubifs_read_node(const struct ubifs_info *c, void *buf, int type, int len,
		    int lnum, int offs);
int ubifs_check_node(const struct ubifs_info *c, const void *buf, int len,
		     int lnum, int offs, int quiet, int must_chk_crc);
int ubifs_leb_read(const struct ubifs_info *c, int lnum, void *buf, int offs,
		   int len, int even_ebadmsg);
void ubifs_scan_destroy(struct ubifs_scan_leb *sleb);

/* The key helpers, straight from the kernel checkout. */
#include "key.h"

/*
 * The node length table, as fs/ubifs/super.c leaves it:
 *  - @early != 0: after init_constants_early (), before the superblock has
 *    been read (the index node maximum is still INT_MAX);
 *  - @early == 0: after init_constants_sb (), with @c->key_len,
 *    @c->hash_len and @c->fanout known.
 */
static inline void ubifs_shim_init_ranges(struct ubifs_info *c, int early)
{
	memset(c->ranges, 0, sizeof(c->ranges));

	c->ranges[UBIFS_PAD_NODE].len  = UBIFS_PAD_NODE_SZ;
	c->ranges[UBIFS_SB_NODE].len   = UBIFS_SB_NODE_SZ;
	c->ranges[UBIFS_MST_NODE].len  = UBIFS_MST_NODE_SZ;
	c->ranges[UBIFS_REF_NODE].len  = UBIFS_REF_NODE_SZ;
	c->ranges[UBIFS_TRUN_NODE].len = UBIFS_TRUN_NODE_SZ;
	c->ranges[UBIFS_CS_NODE].len   = UBIFS_CS_NODE_SZ;
	c->ranges[UBIFS_AUTH_NODE].min_len = UBIFS_AUTH_NODE_SZ;
	c->ranges[UBIFS_AUTH_NODE].max_len = UBIFS_AUTH_NODE_SZ +
				UBIFS_MAX_HMAC_LEN;
	c->ranges[UBIFS_SIG_NODE].min_len = UBIFS_SIG_NODE_SZ;
	c->ranges[UBIFS_SIG_NODE].max_len = c->leb_size - UBIFS_SB_NODE_SZ;

	c->ranges[UBIFS_INO_NODE].min_len  = UBIFS_INO_NODE_SZ;
	c->ranges[UBIFS_INO_NODE].max_len  = UBIFS_MAX_INO_NODE_SZ;
	c->ranges[UBIFS_ORPH_NODE].min_len =
				UBIFS_ORPH_NODE_SZ + sizeof(__le64);
	c->ranges[UBIFS_ORPH_NODE].max_len = c->leb_size;
	c->ranges[UBIFS_DENT_NODE].min_len = UBIFS_DENT_NODE_SZ;
	c->ranges[UBIFS_DENT_NODE].max_len = UBIFS_MAX_DENT_NODE_SZ;
	c->ranges[UBIFS_XENT_NODE].min_len = UBIFS_XENT_NODE_SZ;
	c->ranges[UBIFS_XENT_NODE].max_len = UBIFS_MAX_XENT_NODE_SZ;
	c->ranges[UBIFS_DATA_NODE].min_len = UBIFS_DATA_NODE_SZ;
	c->ranges[UBIFS_DATA_NODE].max_len = UBIFS_MAX_DATA_NODE_SZ;

	if (early) {
		c->ranges[UBIFS_IDX_NODE].min_len =
				UBIFS_IDX_NODE_SZ + UBIFS_BRANCH_SZ;
		c->ranges[UBIFS_IDX_NODE].max_len = INT_MAX;
	} else {
		c->ranges[UBIFS_IDX_NODE].min_len = UBIFS_IDX_NODE_SZ +
			(UBIFS_BRANCH_SZ + c->key_len + c->hash_len) * 1;
		c->ranges[UBIFS_IDX_NODE].max_len = UBIFS_IDX_NODE_SZ +
			(UBIFS_BRANCH_SZ + c->key_len + c->hash_len) * c->fanout;
	}
}

#endif /* HUNT_UBIFS_SHIM_H */
