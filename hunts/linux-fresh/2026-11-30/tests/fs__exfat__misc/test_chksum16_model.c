/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_calc_chksum16()
** Property:  the result equals the exFAT specification's EntrySetChecksum /
**            NameHash recurrence, written bit by bit, over exactly the `len`
**            bytes given, starting from the `chksum` passed in; with
**            CS_DIR_ENTRY the two bytes of the entry's own SetChecksum field
**            (offsetof file.checksum, taken from struct exfat_dentry, not
**            from the literals 2 and 3 in misc.c) do not take part, with
**            CS_DEFAULT every byte does
** Contract:  exFAT specification, the SetChecksum and NameHash field
**            definitions (their EntrySetChecksum / NameHash pseudo-code:
**            rotate right by one, add the byte, SetChecksum leaving out
**            bytes 2 and 3 of the first entry); callers fs/exfat/dir.c:568 (entry
**            set: CS_DIR_ENTRY for the first 32-byte entry, CS_DEFAULT with
**            the running value for the others) and fs/exfat/nls.c:528, 621
**            (name hash: up to 255 UTF-16 units, seed 0, CS_DEFAULT)
** Inputs:    len 0..608 (19 entries x 32 bytes is the largest entry set,
**            510 bytes the longest name), biased to 0..40 around the skipped
**            field; any bytes, in a malloc of exactly len so ASan sees a
**            read past the end; any seed; type CS_DIR_ENTRY or CS_DEFAULT
**            (the two the callers pass)
** Would catch: a rotation the wrong way or by the wrong count; the checksum
**            field skipped under CS_DEFAULT (every secondary entry would lose
**            two bytes of coverage) or not skipped under CS_DIR_ENTRY; a
**            skip at the wrong offsets; one byte too many or too few read
** Artifact risk: none known.  The model is the specification's formula
**            (conditional high bit plus shift), not the kernel's shift-or. */

#include "common.h"

static u16 spec_chksum16 (const u8 * data, int len, u16 seed, int skip_from, int skip_len)
{
  unsigned sum = seed;
  for (int i = 0; i < len; i++) {
    if (i >= skip_from && i < skip_from + skip_len)
      continue;
    sum = ((sum & 1u) ? 0x8000u : 0u) + (sum >> 1) + data[i];
    sum &= 0xffffu;
  }
  return (u16) sum;
}

static void prop_chksum16_matches_spec (hegel_testcase * tc)
{
  int  len      = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, 40) : hegel_draw_int (tc, 0, 608);
  bool dir_type = hegel_draw_bool (tc);
  u16  seed     = (u16) hegel_draw_int (tc, 0, 0xffff);
  u8 * data     = malloc ((size_t) len);
  char buf[96];

  HEGEL_ASSERT (data != NULL || len == 0, "malloc (%d) failed", len);
  if (len > 0) {
    int got = hegel_draw_bytes (tc, len, len, data, len);
    HEGEL_ASSERT_EQ (got, len, "hegel_draw_bytes filled a short buffer");
  }

  snprintf (buf, sizeof (buf), "len=%d type=%s seed=0x%04x", len,
            dir_type ? "CS_DIR_ENTRY" : "CS_DEFAULT", (unsigned) seed);
  hegel_note (tc, buf);

  /* The field the directory-entry checksum leaves out is the entry's own
  ** checksum: where the on-disk struct says it is. */
  int skip_from = (int) offsetof (struct exfat_dentry, dentry.file.checksum);
  int skip_len  = dir_type ? (int) sizeof (__le16) : 0;

  u16 want = spec_chksum16 (data, len, seed, skip_from, skip_len);
  u16 got  = exfat_calc_chksum16 (data, len, seed, dir_type ? CS_DIR_ENTRY : CS_DEFAULT);

  HEGEL_ASSERT_EQ (got, want, "exfat_calc_chksum16 differs from the specification's sum");

  free (data);
}

int main (void)
{
  hegel_run_test_n (prop_chksum16_matches_spec, 2000);
  return 0;
}
