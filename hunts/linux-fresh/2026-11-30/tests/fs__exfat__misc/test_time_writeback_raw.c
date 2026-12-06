/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_get_entry_time() then
**            exfat_set_entry_time() then exfat_get_entry_time(), on
**            timestamp fields holding ANY bits
** Property:  whatever instant the kernel derived from a directory entry's
**            timestamp fields (and reported through stat), writing the inode
**            back keeps it: the same instant when exFAT can store it, the
**            nearest end of 1980-01-01..2107-12-31 UTC otherwise, within
**            two seconds (see check_writeback() in common.h); and the
**            conversion itself stays in bounds and terminates on every
**            input
** Contract:  the fields come from the medium (fs/exfat/namei.c:679-693) and
**            nothing validates them: month 0 or 13..15, day 0, hour 24..31,
**            minute 60..63, seconds 60 and 62, cs 200..255 all reach
**            mktime64().  Zero is the plainest case: a timestamp whose date
**            and time fields were left 0 is read as 1979-11-30 00:00
**            (month 0 and day 0 of 1980, as mktime64() counts them).
**            Write-back is unconditional (fs/exfat/inode.c:58-74); the
**            storable range is fs/exfat/super.c:698-699; the VFS's own
**            clamp is timestamp_truncate(), fs/inode.c:2862
** Inputs:    date and time: any 16 bits each, with half of the draws using
**            0, 0xffff or a year field of 0 or 127 on purpose; cs 0..255;
**            offset byte 0..255; mount: sys_tz on or off, tz_minuteswest
**            -900..900, time_offset -1440..1440; the access-time flavour
**            half of the time
** Would catch: the same wrap as test_time_writeback_valid.c reached through
**            unset or damaged fields (an all-zero date, read as 1979-11-30,
**            becoming 2107-11-30 after one inode update); an out-of-bounds table
**            index or a non-terminating normalisation in the conversions
**            (ASan, the per-case timeout)
** Artifact risk: same as test_time_writeback_valid.c.  If that test is red
**            this one is expected red too; its shrunk counterexample (all
**            fields 0) is the second, weaker form of the same report */

#include "common.h"

static u16 gen_raw_field (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 5)) {
  case 1:  return 0;
  case 2:  return 0xffff;
  case 3:  return (u16) hegel_draw_int (tc, 0, 0x1ff);                  /* year field 0 */
  case 4:  return (u16) (0xfe00 | hegel_draw_int (tc, 0, 0x1ff));       /* year field 127 */
  default: return (u16) hegel_draw_int (tc, 0, 0xffff);
  }
}

static void prop_any_time_survives_writeback (hegel_testcase * tc)
{
  struct exfat_sb_info sbi;

  u16  date       = gen_raw_field (tc);
  u16  time_field = gen_raw_field (tc);
  u8   cs         = (u8) hegel_draw_int (tc, 0, 255);
  bool is_atime   = hegel_draw_bool (tc);
  u8   tz         = gen_utc_offset (tc, &sbi);

  check_writeback (tc, &sbi, tz, date, time_field, cs, is_atime);
}

int main (void)
{
  hegel_run_test_n (prop_any_time_survives_writeback, 3000);
  return 0;
}
