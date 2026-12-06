/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_get_entry_time() then
**            exfat_set_entry_time() then exfat_get_entry_time(): a file's
**            timestamp across lookup, inode write-back and the next lookup
** Property:  a VALID on-disk timestamp that nobody changes is still the same
**            instant after the kernel has written the inode back; when the
**            instant, once the UTC offset is folded in, falls outside what
**            an exFAT entry with offset 0 can hold (before 1980-01-01 UTC or
**            after 2107-12-31 UTC), it comes back as the nearest end of that
**            range, within two seconds, and never on the other side of
**            the range (see check_writeback() in common.h)
** Contract:  fs/exfat/inode.c:58-74 writes crtime, mtime and atime back on
**            every inode update whether or not they changed, from the values
**            fs/exfat/namei.c:679-693 read; fs/exfat/super.c:698-699 declares
**            the storable range; the VFS clamps to it every time it sets a
**            time itself (timestamp_truncate(), fs/inode.c:2862), but the
**            times read from disk never pass there; the FAT driver clamps
**            in the same place (fs/fat/misc.c:253-268).  The input is on-disk
**            data and, here, entirely within the exFAT specification: local
**            time 1980..2107 plus an offset of -16:00..+15:45
** Inputs:    real calendar dates 1980-01-01..2107-12-31 (a third of the
**            draws on the first or last day), real times of day, cs 0..199;
**            offset byte any of the 256 values; mount: sys_tz on or off,
**            tz_minuteswest -900..900, time_offset -1440..1440; the
**            access-time flavour (no 10 ms field) half of the time
** Would catch: the year field wrapping modulo 128 in exfat_set_entry_time
**            ((tm_year - 80) << 9 kept in 16 bits, no range check): a file
**            stamped 1980-01-01 00:00 at UTC+01:00, i.e. 1979-12-31 23:00
**            UTC, would be rewritten as 2107-12-31 23:00 UTC by the first
**            inode update, and a late-2107 time west of UTC as 1980
** Artifact risk: if UBSan reports the left shift of the negative year
**            difference instead of the assert firing, it is the same input
**            and the same line (misc.c:101); GCC does not check shift bases
**            under -fwrapv, the kernel's own dialect, so the assert is the
**            expected report.  The two seconds of slack keep the test green
**            for any reasonable clamp a fix may choose */

#include "common.h"

static void prop_valid_time_survives_writeback (hegel_testcase * tc)
{
  struct exfat_sb_info sbi;
  struct disk_time     d;

  gen_valid_disk_time (tc, &d);
  bool is_atime = hegel_draw_bool (tc);
  u8   tz       = gen_utc_offset (tc, &sbi);

  check_writeback (tc, &sbi, tz, d.date, d.time, d.cs, is_atime);
}

int main (void)
{
  hegel_run_test_n (prop_valid_time_survives_writeback, 3000);
  return 0;
}
