/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Userspace stand-ins for what fs/exfat/misc.c and fs/exfat/exfat_fs.h take
** from the kernel.  Every shim/linux/<x>.h forwards here, so one include
** guard covers them all.
**
** Two kinds of things live here:
**   - kernel declarations reproduced as they are (kdecl.h, GPL-2.0);
**   - test doubles written for this module (below, MIT): a super block and
**     an inode with only the members the exfat code touches, buffer heads
**     that record what was done to them, a printk and a panic that count.
**
** Nothing here replaces a check the exfat code relies on: there is no
** allocator, no lock with behaviour, and no WARN/BUG in misc.c to stand in
** for. */

#ifndef FS_EXFAT_MISC_KSHIM_H
#define FS_EXFAT_MISC_KSHIM_H

/* libc first: kdecl.h renames the identifier `tm` after this point, so every
** libc header that mentions struct tm must already be in. */
#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>           /* S_ISDIR, S_IFDIR, S_IFREG */
#include <sys/types.h>          /* loff_t, mode_t, blkcnt_t */
#include <time.h>

#include <linux/types.h>        /* $(KERNEL)/tools/include: u8..u64, __le16,
                                ** atomic_t, list_head, hlist_head/node */

#include "kdecl.h"

/* kernel/time/timeconv.c exports its one function. */
#define EXPORT_SYMBOL(sym)

/* ---- plain types exfat_fs.h names ---- */

typedef struct { unsigned int val; } kuid_t;
typedef struct { unsigned int val; } kgid_t;
typedef unsigned short umode_t;
typedef u64 sector_t;
typedef struct { s64 counter; } atomic64_t;
typedef struct { int kshim_unused; } spinlock_t;
struct mutex { int kshim_unused; };
struct ratelimit_state { int kshim_unused; };
struct rcu_head { void * kshim_next; void * kshim_func; };

struct nls_table;
struct file;
struct file_operations;
struct inode_operations;
struct dentry;
struct dentry_operations;
struct mnt_idmap;
struct iattr;
struct path;
struct kstat;
struct fstrim_range;
struct writeback_control;

#define atomic64_read(v)     ((v)->counter)
#define atomic64_set(v, i)   ((v)->counter = (i))
#define atomic64_try_cmpxchg(v, oldp, new_) \
  ((v)->counter == *(oldp) ? ((v)->counter = (new_), true) \
                           : (*(oldp) = (v)->counter, false))
#define test_bit(nr, addr)   ((int) ((*(addr) >> (nr)) & 1UL))

/* ---- super block and inode: the members the exfat code reads ---- */

struct super_block {
  unsigned long s_flags;
  unsigned long s_blocksize;
  unsigned char s_blocksize_bits;
  void *        s_fs_info;
  char          s_id[32];
};

static inline bool sb_rdonly (const struct super_block * sb)
{
  return sb->s_flags & SB_RDONLY;
}

struct inode {
  umode_t              i_mode;
  unsigned long        i_ino;
  blkcnt_t             i_blocks;
  struct super_block * i_sb;
  struct timespec64    kshim_atime;
};

static inline struct timespec64 inode_get_atime (const struct inode * inode)
{
  return inode->kshim_atime;
}

static inline struct timespec64 inode_set_atime_to_ts (struct inode * inode,
                                                       struct timespec64 ts)
{
  inode->kshim_atime = ts;
  return ts;
}

/* ---- sys_tz (kernel/time/timekeeping.c): the system time zone ---- */

static struct { int tz_minuteswest; int tz_dsttime; } sys_tz;

/* ---- printk and panic: counted, never formatted (the formats use %pV) ---- */

static int kshim_printk_calls;
static int kshim_panic_calls;

static inline int kshim_printk (const char * fmt, ...)
{
  (void) fmt;
  kshim_printk_calls++;
  return 0;
}

static inline void kshim_panic (const char * fmt, ...)
{
  (void) fmt;
  kshim_panic_calls++;
}

#define pr_err(...)    kshim_printk (__VA_ARGS__)
#define pr_warn(...)   kshim_printk (__VA_ARGS__)
#define pr_info(...)   kshim_printk (__VA_ARGS__)
#define pr_debug(...)  kshim_printk (__VA_ARGS__)
#define panic(...)     kshim_panic (__VA_ARGS__)

/* ---- buffer heads: record every operation ---- */

#define REQ_SYNC  (1UL << 11)

struct buffer_head {
  char *        b_data;
  /* state bits */
  bool          uptodate;
  bool          dirty;
  bool          write_io_error;
  /* what the test asked for */
  bool          fail_write;       /* a submitted write ends in an I/O error */
  int           sync_result;      /* what sync_dirty_buffer returns */
  /* what happened */
  int           n_set_uptodate;
  int           n_mark_dirty;
  int           n_submitted;      /* write_dirty_buffer calls */
  int           n_waited;         /* wait_on_buffer calls */
  int           n_synced;         /* sync_dirty_buffer calls */
  unsigned long last_op_flags;
  int           waited_before_submit;
};

static inline void set_buffer_uptodate (struct buffer_head * bh)
{
  bh->uptodate = true;
  bh->n_set_uptodate++;
}

static inline void mark_buffer_dirty (struct buffer_head * bh)
{
  bh->dirty = true;
  bh->n_mark_dirty++;
}

static inline int sync_dirty_buffer (struct buffer_head * bh)
{
  bh->n_synced++;
  bh->dirty = false;
  return bh->sync_result;
}

static inline void write_dirty_buffer (struct buffer_head * bh, unsigned long op_flags)
{
  bh->n_submitted++;
  bh->last_op_flags = op_flags;
  bh->dirty = false;
  if (bh->fail_write)
    bh->write_io_error = true;
}

static inline void wait_on_buffer (struct buffer_head * bh)
{
  if (bh->n_submitted == 0)
    bh->waited_before_submit++;
  bh->n_waited++;
}

static inline int buffer_write_io_error (const struct buffer_head * bh)
{
  return bh->write_io_error;
}

static inline void brelse (struct buffer_head * bh)
{
  (void) bh;
}

#endif /* FS_EXFAT_MISC_KSHIM_H */
