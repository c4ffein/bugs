/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_calc_chksum32()
** Property:  the result equals the exFAT specification's BootChecksum /
**            TableChecksum recurrence, written bit by bit, over exactly the
**            `len` bytes given, starting from the `chksum` passed in; with
**            CS_BOOT_SECTOR the VolumeFlags and PercentInUse bytes (their
**            offsets taken from struct boot_sector, not from the literals
**            106, 107 and 112 in misc.c) do not take part, with CS_DEFAULT
**            every byte does
** Contract:  exFAT specification, the Main and Backup Boot Checksum
**            sub-regions (BootChecksum pseudo-code: rotate right by one, add
**            the byte, skipping VolumeFlags and PercentInUse) and the
**            up-case table's TableChecksum field; callers
**            fs/exfat/super.c:585 (11 sectors chained, CS_BOOT_SECTOR for
**            sector 0 only) and fs/exfat/nls.c:690 (up-case table, sector by
**            sector, CS_DEFAULT)
** Inputs:    len 0..4096 (the largest exFAT sector), biased to 0..128 around
**            the skipped bytes; any bytes, in a malloc of exactly len so
**            ASan sees a read past the end; any seed; type CS_BOOT_SECTOR or
**            CS_DEFAULT (the two the callers pass)
** Would catch: a wrong skip offset (the mount-time check would then depend
**            on the dirty flag or on PercentInUse, which the kernel rewrites
**            without touching the checksum sector); bytes skipped under
**            CS_DEFAULT; a 16-bit truncation of the running sum; one byte
**            too many or too few read
** Artifact risk: none known.  The model is the specification's formula
**            (conditional high bit plus shift), not the kernel's shift-or;
**            the test would also go red if struct boot_sector's layout and
**            the literals in misc.c ever disagreed, which is a finding. */

#include "common.h"

static u32 spec_chksum32 (const u8 * data, int len, u32 seed, const bool * skip, int n_skip)
{
  u64 sum = seed;
  for (int i = 0; i < len; i++) {
    if (i < n_skip && skip[i])
      continue;
    sum = ((sum & 1u) ? 0x80000000ull : 0ull) + (sum >> 1) + data[i];
    sum &= 0xffffffffull;
  }
  return (u32) sum;
}

static void prop_chksum32_matches_spec (hegel_testcase * tc)
{
  int   len       = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, 128)
                                         : hegel_draw_int (tc, 0, 4096);
  bool  boot_type = hegel_draw_bool (tc);
  u32   seed      = (u32) hegel_draw_u64 (tc, 0, 0xffffffffull);
  u8 *  data      = malloc ((size_t) len);
  bool  skip[sizeof (struct boot_sector)];
  char  buf[96];

  HEGEL_ASSERT (data != NULL || len == 0, "malloc (%d) failed", len);
  if (len > 0) {
    int filled = hegel_draw_bytes (tc, len, len, data, len);
    HEGEL_ASSERT_EQ (filled, len, "hegel_draw_bytes filled a short buffer");
  }

  snprintf (buf, sizeof (buf), "len=%d type=%s seed=0x%08x", len,
            boot_type ? "CS_BOOT_SECTOR" : "CS_DEFAULT", (unsigned) seed);
  hegel_note (tc, buf);

  /* The fields the boot checksum leaves out, where the on-disk struct says
  ** they are: VolumeFlags (two bytes) and PercentInUse (one). */
  memset (skip, 0, sizeof (skip));
  if (boot_type) {
    size_t vol_flags = offsetof (struct boot_sector, vol_flags);
    size_t percent   = offsetof (struct boot_sector, percent_in_use);
    skip[vol_flags]     = true;
    skip[vol_flags + 1] = true;
    skip[percent]       = true;
  }

  u32 want = spec_chksum32 (data, len, seed, skip, (int) sizeof (skip));
  u32 got  = exfat_calc_chksum32 (data, len, seed, boot_type ? CS_BOOT_SECTOR : CS_DEFAULT);

  HEGEL_ASSERT_EQ (got, want, "exfat_calc_chksum32 differs from the specification's sum");

  free (data);
}

int main (void)
{
  hegel_run_test_n (prop_chksum32_matches_spec, 2000);
  return 0;
}
