/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_truncate_atime(),
**            exfat_truncate_inode_atime(), against exfat_set_entry_time() /
**            exfat_get_entry_time() in their access-time form (no 10 ms
**            field: NULL on write, 0 on read)
** Property:  the access time the kernel keeps in memory after
**            exfat_truncate_atime() is exactly the one a remount would read
**            back from the entry it writes: truncating then storing loses
**            nothing more, and storing without truncating then reading
**            gives the truncated value.  The truncation itself rounds down
**            to an even second (never up, never by two or more), clears the
**            nanoseconds, and is idempotent
** Contract:  misc.c:118-122 ("The timestamp for access_time has double
**            seconds granularity ... atime also has only a 2-second
**            resolution"); callers set atime then truncate it so that the
**            cached inode matches the medium: fs/exfat/file.c:463,
**            fs/exfat/namei.c:589, 816, 821, 865, 970, 979, 1297,
**            fs/exfat/super.c:405, and fs/exfat/file.c:386 for what stat
**            reports; the entry is written with a NULL time_cs at
**            fs/exfat/inode.c:70-74 and read with 0 at namei.c:689-693
** Inputs:    tv_sec in [EXFAT_MIN_TIMESTAMP_SECS, EXFAT_MAX_TIMESTAMP_SECS]
**            (what the VFS clamps to), a third of the draws within two days
**            of either end; tv_nsec 0..999999999; mount options drawn
** Would catch: rounding to the nearest even second, or up; an odd second
**            that survives in memory (or in stat) and vanishes at remount;
**            the write path looking at a 10 ms pointer it was not given
** Artifact risk: struct inode is the shim's (shim/kshim.h) and
**            inode_get_atime() / inode_set_atime_to_ts() are plain accessors
**            of it, as the kernel's are of the real inode */

#include "common.h"

static void prop_truncated_atime_is_what_disk_holds (hegel_testcase * tc)
{
  struct exfat_sb_info sbi;
  struct timespec64    ts;
  char   buf[160];

  int where = hegel_draw_int (tc, 0, 2);
  if (where == 1)
    ts.tv_sec = hegel_draw_i64 (tc, EXFAT_MIN_TIMESTAMP_SECS,
                                EXFAT_MIN_TIMESTAMP_SECS + 2 * CAL_DAY);
  else if (where == 2)
    ts.tv_sec = hegel_draw_i64 (tc, EXFAT_MAX_TIMESTAMP_SECS - 2 * CAL_DAY,
                                EXFAT_MAX_TIMESTAMP_SECS);
  else
    ts.tv_sec = hegel_draw_i64 (tc, EXFAT_MIN_TIMESTAMP_SECS, EXFAT_MAX_TIMESTAMP_SECS);
  ts.tv_nsec = (long) hegel_draw_i64 (tc, 0, 999999999);
  (void) gen_utc_offset (tc, &sbi);

  snprintf (buf, sizeof (buf), "atime = %lld s + %ld ns", (long long) ts.tv_sec, ts.tv_nsec);
  hegel_note (tc, buf);

  /* The truncation, on its own terms. */
  struct timespec64 cut = ts;
  exfat_truncate_atime (&cut);
  HEGEL_ASSERT_EQ (cut.tv_nsec, 0, "nanoseconds kept");
  HEGEL_ASSERT_EQ (cut.tv_sec % 2, 0, "odd second kept");
  HEGEL_ASSERT_LE (cut.tv_sec, ts.tv_sec, "rounded up");
  HEGEL_ASSERT_LE (ts.tv_sec - cut.tv_sec, 1, "rounded down by more than one second");

  struct timespec64 twice = cut;
  exfat_truncate_atime (&twice);
  HEGEL_ASSERT (twice.tv_sec == cut.tv_sec && twice.tv_nsec == cut.tv_nsec,
                "truncating twice differs from truncating once");

  /* The inode form does the same to the inode's atime. */
  struct inode inode;
  memset (&inode, 0, sizeof (inode));
  inode.kshim_atime = ts;
  exfat_truncate_inode_atime (&inode);
  HEGEL_ASSERT (inode.kshim_atime.tv_sec == cut.tv_sec && inode.kshim_atime.tv_nsec == 0,
                "exfat_truncate_inode_atime left %lld s + %ld ns, exfat_truncate_atime %lld s",
                (long long) inode.kshim_atime.tv_sec, inode.kshim_atime.tv_nsec,
                (long long) cut.tv_sec);

  /* What the medium holds for the untruncated time... */
  u8     tz_raw = 0x55, tz_cut = 0x55;
  __le16 time_raw = cpu_to_le16 (0x5555), date_raw = cpu_to_le16 (0x5555);
  __le16 time_cut = cpu_to_le16 (0x5555), date_cut = cpu_to_le16 (0x5555);
  struct timespec64 arg = ts;
  exfat_set_entry_time (&sbi, &arg, &tz_raw, &time_raw, &date_raw, NULL);
  arg = cut;
  exfat_set_entry_time (&sbi, &arg, &tz_cut, &time_cut, &date_cut, NULL);

  /* ...is what it holds for the truncated one... */
  HEGEL_ASSERT_EQ (le16_to_cpu (date_raw), le16_to_cpu (date_cut), "date field");
  HEGEL_ASSERT_EQ (le16_to_cpu (time_raw), le16_to_cpu (time_cut), "time field");
  HEGEL_ASSERT_EQ (tz_raw, tz_cut, "offset byte");

  /* ...and reads back as the truncated time. */
  struct timespec64 back = { .tv_sec = -1, .tv_nsec = -1 };
  exfat_get_entry_time (&sbi, &back, tz_raw, time_raw, date_raw, 0);
  HEGEL_ASSERT_EQ (back.tv_sec, cut.tv_sec,
                   "the in-memory atime differs from the one a remount reads");
  HEGEL_ASSERT_EQ (back.tv_nsec, 0, "an access time read back with nanoseconds");
}

int main (void)
{
  hegel_run_test_n (prop_truncated_atime_is_what_disk_holds, 3000);
  return 0;
}
