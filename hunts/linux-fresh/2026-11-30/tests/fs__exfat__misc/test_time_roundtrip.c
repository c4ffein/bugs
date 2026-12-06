/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_set_entry_time(), exfat_get_entry_time()
**            (with the kernel's time64_to_tm() and mktime64())
** Property:  a time the VFS can hand to exFAT, written to a directory entry
**            and read back, is the same instant rounded down to 10 ms,
**            whatever the mount's time zone options; and what is written is
**            a well-formed exFAT timestamp: month 1..12, day 1..31, hour
**            0..23, minute 0..59, two-second count 0..29, 10 ms count
**            0..199, offset byte exactly "valid, UTC" (0x80)
** Contract:  fs/exfat/super.c:697-699 declares what the file system stores
**            (s_time_gran = 10 ms, s_time_min = 1980-01-01, s_time_max =
**            2107-12-31 23:59:59), and the VFS clamps and truncates to that
**            (timestamp_truncate(), fs/inode.c:2857); misc.c:92 ("Convert
**            linear UNIX date to a EXFAT time/date pair"), misc.c:106
**            ("time_cs field represent 0 ~ 199cs"), misc.c:111-115 (offset
**            0 with the valid bit: local time and UTC are the same); the
**            pair is used as write (fs/exfat/inode.c:58-68, dir.c:440-449)
**            then read after a remount (fs/exfat/namei.c:679-688)
** Inputs:    tv_sec in [EXFAT_MIN_TIMESTAMP_SECS, EXFAT_MAX_TIMESTAMP_SECS],
**            a third of the draws within two days of either end; tv_nsec
**            0..999999999 (the kernel truncates only some of the times it
**            stores, the result must be the 10 ms floor either way); mount
**            options drawn and expected to be ignored, since the entry
**            carries a valid offset
** Would catch: the odd second lost or doubled between the two-second field
**            and the 10 ms field; the 10 ms count overflowing its byte; a
**            year off by one at either end of the 7-bit field; time64_to_tm
**            and mktime64 disagreeing on a leap day; the offset byte left
**            without its valid bit, so the mount's time_offset shifts every
**            time the kernel itself wrote
** Artifact risk: none known */

#include "common.h"

static void prop_time_roundtrip (hegel_testcase * tc)
{
  struct exfat_sb_info sbi;
  struct timespec64    ts, back = { .tv_sec = -1, .tv_nsec = -1 };
  u8     tz = 0x55, cs = 0xff;
  __le16 time_field = cpu_to_le16 (0x5555), date = cpu_to_le16 (0x5555);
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

  /* Mount options: drawn, and expected not to matter. */
  (void) gen_utc_offset (tc, &sbi);

  snprintf (buf, sizeof (buf), "ts = %lld s + %ld ns; mount: sys_tz=%d minuteswest=%d "
            "time_offset=%d", (long long) ts.tv_sec, ts.tv_nsec,
            (int) sbi.options.sys_tz, sys_tz.tz_minuteswest, sbi.options.time_offset);
  hegel_note (tc, buf);

  struct timespec64 arg = ts;
  exfat_set_entry_time (&sbi, &arg, &tz, &time_field, &date, &cs);

  u16 t = le16_to_cpu (time_field);
  u16 d = le16_to_cpu (date);
  snprintf (buf, sizeof (buf), "written: date=0x%04x time=0x%04x cs=%d tz=0x%02x",
            (unsigned) d, (unsigned) t, (int) cs, (unsigned) tz);
  hegel_note (tc, buf);

  /* What is on disk is a well-formed timestamp. */
  HEGEL_ASSERT_EQ (tz, EXFAT_TZ_VALID, "offset byte is not 'valid, UTC'");
  int mon = (d >> 5) & 0xf, day = d & 0x1f, year = 1980 + (d >> 9);
  HEGEL_ASSERT (mon >= 1 && mon <= 12, "month field %d", mon);
  HEGEL_ASSERT (day >= 1 && day <= cal_days_in_month (year, mon),
                "day field %d in %04d-%02d", day, year, mon);
  HEGEL_ASSERT_LE (t >> 11, 23, "hour field");
  HEGEL_ASSERT_LE ((t >> 5) & 0x3f, 59, "minute field");
  HEGEL_ASSERT_LE (t & 0x1f, 29, "two-second field");
  HEGEL_ASSERT_LE (cs, 199, "10 ms field");

  /* And it reads back as the same instant, to 10 ms. */
  exfat_get_entry_time (&sbi, &back, tz, time_field, date, cs);
  HEGEL_ASSERT_EQ (back.tv_sec, ts.tv_sec, "seconds changed across write and read");
  HEGEL_ASSERT_EQ (back.tv_nsec, ts.tv_nsec - ts.tv_nsec % CAL_10MS_NS,
                   "nanoseconds are not the 10 ms floor");
}

int main (void)
{
  hegel_run_test_n (prop_time_roundtrip, 3000);
  return 0;
}
