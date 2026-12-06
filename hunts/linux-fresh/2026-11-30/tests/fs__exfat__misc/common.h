/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* fs/exfat/misc.c for the tests of this module: the kernel file itself,
** compiled here (with the sanitizers) together with the two kernel functions
** its time conversions call, plus the generators the time tests share.
**
** What is compiled, straight from the checkout:
**   - kernel/time/timeconv.c   time64_to_tm(), the whole file;
**   - gen/mktime64.inc         mktime64(), cut out of kernel/time/time.c by
**                              the Makefile at build time (the rest of that
**                              file is syscalls and jiffies; never committed);
**   - fs/exfat/misc.c          the target, with the real exfat_raw.h and
**                              exfat_fs.h (found next to it).
** The Makefile puts $(KERNEL)/fs/exfat and $(KERNEL)/kernel/time on the
** include path for the two "x.c" includes below; <linux/...> comes from
** shim/ and $(KERNEL)/tools/include.
**
** Configuration: misc.c has no CONFIG_* variant.  64-bit little-endian. */

#ifndef FS_EXFAT_MISC_COMMON_H
#define FS_EXFAT_MISC_COMMON_H

#include "hegel_c.h"

#include "kshim.h"

#include "timeconv.c"
#include "gen/mktime64.inc"
#include "misc.c"

/* ---- an independent calendar (plain loops; nothing shared with the kernel's
** Gauss / Neri-Schneider arithmetic) ---- */

#define CAL_MINUTE  60LL
#define CAL_HOUR    (60 * CAL_MINUTE)
#define CAL_DAY     (24 * CAL_HOUR)
#define CAL_10MS_NS 10000000L

static bool cal_is_leap (int year)
{
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static int cal_days_in_month (int year, int mon /* 1..12 */)
{
  static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  return days[mon - 1] + ((mon == 2 && cal_is_leap (year)) ? 1 : 0);
}

/* Seconds from 1970-01-01 00:00:00 to the given civil time, year >= 1970. */
static long long cal_epoch_secs (int year, int mon, int day, int hour, int minute, int sec)
{
  long long days = 0;
  for (int y = 1970; y < year; y++)
    days += cal_is_leap (y) ? 366 : 365;
  for (int m = 1; m < mon; m++)
    days += cal_days_in_month (year, m);
  days += day - 1;
  return days * CAL_DAY + hour * CAL_HOUR + minute * CAL_MINUTE + sec;
}

/* ---- one timestamp as a file directory entry stores it ---- */

struct disk_time {
  u16 date;       /* year - 1980 : 7, month : 4, day : 5 */
  u16 time;       /* hour : 5, minute : 6, second / 2 : 5 */
  u8  cs;         /* 10 ms increments, 0..199 */
  /* the fields it was packed from, for notes and models */
  int year, mon, day, hour, minute, sec2;
};

static void disk_time_pack (struct disk_time * d)
{
  d->date = (u16) (((d->year - 1980) << 9) | (d->mon << 5) | d->day);
  d->time = (u16) ((d->hour << 11) | (d->minute << 5) | d->sec2);
}

/* A timestamp the exFAT specification calls valid: a real calendar date in
** 1980..2107, a real time of day, 0..199 centiseconds.  One draw in three
** sits on the first or the last day of the range, on purpose. */
static void gen_valid_disk_time (hegel_testcase * tc, struct disk_time * d)
{
  int where = hegel_draw_int (tc, 0, 2);
  if (where == 1) {
    d->year = 1980; d->mon = 1; d->day = 1;
  } else if (where == 2) {
    d->year = 2107; d->mon = 12; d->day = 31;
  } else {
    d->year = hegel_draw_int (tc, 1980, 2107);
    d->mon  = hegel_draw_int (tc, 1, 12);
    d->day  = hegel_draw_int (tc, 1, cal_days_in_month (d->year, d->mon));
  }
  d->hour   = hegel_draw_int (tc, 0, 23);
  d->minute = hegel_draw_int (tc, 0, 59);
  d->sec2   = hegel_draw_int (tc, 0, 29);
  d->cs     = (u8) hegel_draw_int (tc, 0, 199);
  disk_time_pack (d);
}

/* ---- where the UTC offset comes from ----
** The entry's own offset byte (bit 7 = valid, low 7 bits = quarter hours,
** two's complement) or, when that bit is clear, the mount: sys_tz (the
** system zone, settimeofday(2) keeps it within +-15 h, kernel/time/time.c:192)
** or time_offset=<minutes> (fs/exfat/super.c:338 accepts -1440..1440). */
static u8 gen_utc_offset (hegel_testcase * tc, struct exfat_sb_info * sbi)
{
  bool valid = hegel_draw_bool (tc);
  int  low7  = hegel_draw_int (tc, 0, 127);

  memset (sbi, 0, sizeof (*sbi));
  sbi->options.sys_tz      = hegel_draw_bool (tc) ? 1 : 0;
  sbi->options.time_offset = hegel_draw_int (tc, -24 * 60, 24 * 60);
  sys_tz.tz_minuteswest    = hegel_draw_int (tc, -15 * 60, 15 * 60);
  return (u8) ((valid ? EXFAT_TZ_VALID : 0) | low7);
}

static void note_disk_input (hegel_testcase * tc, const struct exfat_sb_info * sbi,
                             u8 tz, u16 date, u16 time_field, u8 cs)
{
  char buf[256];
  snprintf (buf, sizeof (buf),
            "on disk: date=0x%04x (%d-%02d-%02d) time=0x%04x (%02d:%02d:%02d) cs=%d "
            "tz=0x%02x; mount: sys_tz=%d minuteswest=%d time_offset=%d",
            (unsigned) date, 1980 + (date >> 9), (date >> 5) & 0xf, date & 0x1f,
            (unsigned) time_field, time_field >> 11, (time_field >> 5) & 0x3f,
            (time_field & 0x1f) * 2, (int) cs, (unsigned) tz,
            (int) sbi->options.sys_tz, sys_tz.tz_minuteswest, sbi->options.time_offset);
  hegel_note (tc, buf);
}

/* ---- the write-back property, shared by test_time_writeback_{valid,raw}.c ----
**
** What the kernel does with a file whose timestamps nobody changes:
** exfat_get_entry_time() at lookup (fs/exfat/namei.c:679-693), the result
** kept in the inode (fs/exfat/inode.c:411-414), exfat_set_entry_time() on
** every inode write-back (fs/exfat/inode.c:58-74), and exfat_get_entry_time()
** again after the next mount.  `is_atime` picks the access-time flavour of
** each call (no centisecond field: 0 on read, NULL on write).
**
** The file's time must come back as it was.  exFAT can only store
** 1980-01-01 .. 2107-12-31 UTC once the offset is folded in (the kernel
** always writes offset 0, misc.c:115), so for an instant outside
** [EXFAT_MIN_TIMESTAMP_SECS, EXFAT_MAX_TIMESTAMP_SECS] the most that can be
** asked is the nearest representable one: what the VFS does to every time
** it sets itself (timestamp_truncate(), fs/inode.c:2862) and what the FAT
** driver does in the same place (fs/fat/misc.c:253-268).  Two seconds of
** slack on that clamp, for whichever rounding a fix picks.  A write-back
** that keeps such an instant exactly (it could, by storing a non-zero UTC
** offset instead of clamping) is accepted too: only a changed instant that
** is not the nearest end of the range is a failure. */
static void check_writeback (hegel_testcase * tc, struct exfat_sb_info * sbi,
                             u8 tz, u16 date, u16 time_field, u8 cs, bool is_atime)
{
  struct timespec64 ts1 = { .tv_sec = -1, .tv_nsec = -1 };
  struct timespec64 ts2 = { .tv_sec = -1, .tv_nsec = -1 };
  struct timespec64 in_inode;
  u8     tz2 = 0x55, cs2 = 0;
  __le16 time2 = cpu_to_le16 (0x5555), date2 = cpu_to_le16 (0x5555);
  char   buf[256];

  if (is_atime)
    cs = 0;
  note_disk_input (tc, sbi, tz, date, time_field, cs);

  exfat_get_entry_time (sbi, &ts1, tz, cpu_to_le16 (time_field), cpu_to_le16 (date), cs);

  snprintf (buf, sizeof (buf), "read as: %lld s %ld ns since the epoch (%s)",
            (long long) ts1.tv_sec, ts1.tv_nsec, is_atime ? "atime" : "ctime/mtime");
  hegel_note (tc, buf);

  in_inode = ts1;
  exfat_set_entry_time (sbi, &in_inode, &tz2, &time2, &date2, is_atime ? NULL : &cs2);
  HEGEL_ASSERT (in_inode.tv_sec == ts1.tv_sec && in_inode.tv_nsec == ts1.tv_nsec,
                "exfat_set_entry_time changed the inode's own copy of the time");

  snprintf (buf, sizeof (buf), "written back as: date=0x%04x time=0x%04x cs=%d tz=0x%02x",
            (unsigned) le16_to_cpu (date2), (unsigned) le16_to_cpu (time2),
            (int) cs2, (unsigned) tz2);
  hegel_note (tc, buf);

  exfat_get_entry_time (sbi, &ts2, tz2, time2, date2, cs2);

  if (ts1.tv_sec >= EXFAT_MIN_TIMESTAMP_SECS && ts1.tv_sec <= EXFAT_MAX_TIMESTAMP_SECS) {
    HEGEL_ASSERT_EQ (ts2.tv_sec, ts1.tv_sec,
                     "a representable time changed across write-back");
    HEGEL_ASSERT_EQ (ts2.tv_nsec, ts1.tv_nsec,
                     "a representable time lost its 10 ms part across write-back");
  } else if (ts2.tv_sec == ts1.tv_sec && ts2.tv_nsec == ts1.tv_nsec) {
    /* Outside the UTC range but kept exactly: nothing was lost. */
  } else if (ts1.tv_sec < EXFAT_MIN_TIMESTAMP_SECS) {
    HEGEL_ASSERT (ts2.tv_sec >= EXFAT_MIN_TIMESTAMP_SECS
                  && ts2.tv_sec <= EXFAT_MIN_TIMESTAMP_SECS + 2,
                  "a time %lld s before 1980-01-01 UTC came back %lld s after it "
                  "(read %lld, re-read %lld)",
                  (long long) (EXFAT_MIN_TIMESTAMP_SECS - ts1.tv_sec),
                  (long long) (ts2.tv_sec - EXFAT_MIN_TIMESTAMP_SECS),
                  (long long) ts1.tv_sec, (long long) ts2.tv_sec);
  } else {
    HEGEL_ASSERT (ts2.tv_sec <= EXFAT_MAX_TIMESTAMP_SECS
                  && ts2.tv_sec >= EXFAT_MAX_TIMESTAMP_SECS - 2,
                  "a time %lld s after 2107-12-31 23:59:59 UTC came back %lld s before it "
                  "(read %lld, re-read %lld)",
                  (long long) (ts1.tv_sec - EXFAT_MAX_TIMESTAMP_SECS),
                  (long long) (EXFAT_MAX_TIMESTAMP_SECS - ts2.tv_sec),
                  (long long) ts1.tv_sec, (long long) ts2.tv_sec);
  }
}

#endif /* FS_EXFAT_MISC_COMMON_H */
