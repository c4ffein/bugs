/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_get_entry_time() (with exfat_adjust_tz(),
**            exfat_tz_offset(), and the kernel's mktime64())
** Property:  for every valid exFAT timestamp, the timespec the kernel hands
**            to the inode is the UTC instant the fields denote: a calendar
**            written with plain loops gives the local second count, the
**            10 ms field adds 0..1.99 s, and the UTC offset is subtracted:
**            the entry's own when its valid bit is set (7 bits, two's
**            complement, quarter hours), else the mount's (sys_tz, or
**            time_offset minutes east)
** Contract:  misc.c:67 ("Convert a EXFAT time/date pair to a UNIX date"),
**            misc.c:78 ("time_cs field represent 0 ~ 199cs"), misc.c:86
**            ("Adjust timezone to UTC0"); exFAT specification, the
**            Timestamp, 10msIncrement and UtcOffset field definitions;
**            callers fs/exfat/namei.c:679-693, whose results become the
**            inode's times (fs/exfat/inode.c:411-414)
** Inputs:    real calendar dates 1980-01-01..2107-12-31 (a third of the
**            draws on the first or last day), real times of day, cs 0..199
**            (0 for the access-time flavour, which has no such field);
**            offset byte any of the 256 values; mount: sys_tz on or off,
**            tz_minuteswest -900..900 (settimeofday's limit), time_offset
**            -1440..1440 (the mount option's limit)
** Would catch: a field shifted or masked wrongly (month taken from 5 bits);
**            a leap-year slip (2100 is not one) between here and mktime64;
**            the offset's sign bit handled as a magnitude; the offset
**            applied with the wrong sign, or the mount's offset applied on
**            top of a valid entry offset; odd seconds from the 10 ms field
**            lost; sys_tz's west-positive sign not flipped
** Artifact risk: gen/mktime64.inc is the kernel's mktime64() cut out of
**            kernel/time/time.c by the Makefile; if the cut is wrong the
**            module does not build (it cannot be silently different) */

#include "common.h"

static void prop_get_entry_time_matches_calendar (hegel_testcase * tc)
{
  struct exfat_sb_info sbi;
  struct disk_time     d;
  struct timespec64    ts = { .tv_sec = -1, .tv_nsec = -1 };

  gen_valid_disk_time (tc, &d);
  bool is_atime = hegel_draw_bool (tc);
  if (is_atime)
    d.cs = 0;
  u8 tz = gen_utc_offset (tc, &sbi);

  note_disk_input (tc, &sbi, tz, d.date, d.time, d.cs);

  /* The model.  Local wall-clock seconds, then the centiseconds. */
  long long local = cal_epoch_secs (d.year, d.mon, d.day, d.hour, d.minute, d.sec2 * 2);
  long long ms    = (long long) d.cs * 10;
  long long want_sec  = local + ms / 1000;
  long      want_nsec = (long) (ms % 1000) * 1000000L;

  /* Minutes east of UTC: local = UTC + east. */
  long long east_minutes;
  if (tz & 0x80) {
    int quarter_hours = tz & 0x7f;
    if (quarter_hours >= 64)
      quarter_hours -= 128;                     /* sign-extend 7 bits */
    east_minutes = 15LL * quarter_hours;
  } else if (sbi.options.sys_tz) {
    east_minutes = -(long long) sys_tz.tz_minuteswest;
  } else {
    east_minutes = sbi.options.time_offset;
  }
  want_sec -= east_minutes * 60;

  exfat_get_entry_time (&sbi, &ts, tz, cpu_to_le16 (d.time), cpu_to_le16 (d.date), d.cs);

  HEGEL_ASSERT_EQ (ts.tv_sec, want_sec,
                   "seconds: %04d-%02d-%02d %02d:%02d:%02d + %d cs, %lld min east of UTC",
                   d.year, d.mon, d.day, d.hour, d.minute, d.sec2 * 2, (int) d.cs,
                   east_minutes);
  HEGEL_ASSERT_EQ (ts.tv_nsec, want_nsec, "nanoseconds for cs=%d", (int) d.cs);
}

int main (void)
{
  hegel_run_test_n (prop_get_entry_time_matches_calendar, 3000);
  return 0;
}
