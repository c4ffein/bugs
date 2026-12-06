/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_calc_chksum16(), exfat_calc_chksum32()
** Property:  changing one byte of the buffer changes the checksum if and
**            only if that byte is not one the checksum type leaves out:
**            the entry's own SetChecksum field under CS_DIR_ENTRY, the boot
**            sector's VolumeFlags and PercentInUse under CS_BOOT_SECTOR,
**            nothing under CS_DEFAULT
** Contract:  both directions are relied on.  "If": every other byte is
**            covered (each step is rotate-then-add, a bijection of the
**            running sum for a fixed byte and injective in the byte, so a
**            single changed byte always shows).  "Only if":
**            exfat_update_dir_chksum() stores the sum into the very entry
**            it summed (fs/exfat/dir.c:568-572), and the kernel rewrites
**            VolumeFlags in the boot sector at run time without touching the
**            checksum sector that exfat_verify_boot_region() compares
**            against at the next mount (fs/exfat/super.c:585)
** Inputs:    16-bit sum over one 32-byte entry or more (len 4..608), 32-bit
**            sum over at least the first 113 bytes of a sector (len
**            113..4096) or any length for CS_DEFAULT; any bytes, exact-size
**            malloc; the changed index anywhere in the buffer, half of the
**            time forced onto one of the left-out bytes; the new value any
**            byte different from the old one
** Would catch: a left-out byte off by one (112 vs 113); a type test
**            inverted, so secondary entries lose bytes 2-3 (name characters
**            there could change with a valid checksum); a volume that fails
**            the boot checksum at mount after it was marked dirty
** Artifact risk: none known */

#include "common.h"

static void prop_chksum_covers_exactly (hegel_testcase * tc)
{
  bool wide  = hegel_draw_bool (tc);                /* 32-bit sum, else 16-bit */
  bool typed = hegel_draw_bool (tc);                /* CS_BOOT_SECTOR / CS_DIR_ENTRY */
  int  type  = typed ? (wide ? CS_BOOT_SECTOR : CS_DIR_ENTRY) : CS_DEFAULT;
  char buf[128];

  /* The bytes this type leaves out, from the on-disk structs. */
  int left_out[3];
  int n_left_out = 0;
  if (typed && wide) {
    left_out[n_left_out++] = (int) offsetof (struct boot_sector, vol_flags);
    left_out[n_left_out++] = (int) offsetof (struct boot_sector, vol_flags) + 1;
    left_out[n_left_out++] = (int) offsetof (struct boot_sector, percent_in_use);
  } else if (typed) {
    left_out[n_left_out++] = (int) offsetof (struct exfat_dentry, dentry.file.checksum);
    left_out[n_left_out++] = (int) offsetof (struct exfat_dentry, dentry.file.checksum) + 1;
  }

  int min_len = 1;
  if (typed)
    min_len = left_out[n_left_out - 1] + 1;
  int len = hegel_draw_int (tc, min_len, wide ? 4096 : 608);

  int idx;
  if (typed && hegel_draw_bool (tc))
    idx = left_out[hegel_draw_int (tc, 0, n_left_out - 1)];
  else
    idx = hegel_draw_int (tc, 0, len - 1);

  u32 seed  = (u32) hegel_draw_u64 (tc, 0, wide ? 0xffffffffull : 0xffffull);
  int delta = hegel_draw_int (tc, 1, 255);          /* new = old + delta mod 256 */

  u8 * data = malloc ((size_t) len);
  HEGEL_ASSERT (data != NULL, "malloc (%d) failed", len);
  int filled = hegel_draw_bytes (tc, len, len, data, len);
  HEGEL_ASSERT_EQ (filled, len, "hegel_draw_bytes filled a short buffer");

  bool is_left_out = false;
  for (int i = 0; i < n_left_out; i++)
    if (left_out[i] == idx)
      is_left_out = true;

  snprintf (buf, sizeof (buf), "%s type=%d len=%d changed byte %d (+%d)%s",
            wide ? "chksum32" : "chksum16", type, len, idx, delta,
            is_left_out ? ", a left-out byte" : "");
  hegel_note (tc, buf);

  u32 before = wide ? exfat_calc_chksum32 (data, len, seed, type)
                    : exfat_calc_chksum16 (data, len, (u16) seed, type);
  data[idx] = (u8) (data[idx] + delta);
  u32 after  = wide ? exfat_calc_chksum32 (data, len, seed, type)
                    : exfat_calc_chksum16 (data, len, (u16) seed, type);

  if (is_left_out)
    HEGEL_ASSERT_EQ (after, before, "the checksum depends on a byte its type leaves out");
  else
    HEGEL_ASSERT_NE (after, before, "a covered byte changed and the checksum did not");

  free (data);
}

int main (void)
{
  hegel_run_test_n (prop_chksum_covers_exactly, 2000);
  return 0;
}
