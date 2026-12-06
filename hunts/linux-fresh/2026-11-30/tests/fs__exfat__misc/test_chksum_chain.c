/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_calc_chksum16(), exfat_calc_chksum32()
** Property:  a buffer summed in one call gives the same value as the same
**            buffer cut in three at any two points and summed piece by
**            piece, each piece seeded with the value the previous one
**            returned and typed CS_DEFAULT after the first: the returned
**            value is the whole state of the sum
** Contract:  every multi-buffer caller chains this way and compares or
**            stores the last value: fs/exfat/dir.c:563-573 (one call per
**            32-byte entry of a set, the first CS_DIR_ENTRY),
**            fs/exfat/super.c:568-587 (one call per boot-region sector, the
**            first CS_BOOT_SECTOR), fs/exfat/nls.c:690 (one call per sector
**            of the up-case table).  The on-disk value is defined over the
**            whole region, so the cut points (entry size, sector size) must
**            not matter
** Inputs:    len 0..1024, any bytes, in a malloc of exactly len; cuts
**            0 <= a <= b <= len, drawn after len; any seed; the first piece
**            is typed CS_DIR_ENTRY (16-bit) or CS_BOOT_SECTOR (32-bit) only
**            when it holds all the bytes that type leaves out (a >= 4, a >=
**            113), as the callers' first pieces do, else CS_DEFAULT
** Would catch: state kept outside the returned value; a skip keyed on the
**            position within the piece that leaks into CS_DEFAULT pieces; a
**            piece whose first or last byte is dropped or read twice
** Artifact risk: none known */

#include "common.h"

static void prop_chksum_chains (hegel_testcase * tc)
{
  bool wide = hegel_draw_bool (tc);                 /* 32-bit sum, else 16-bit */
  int  len  = hegel_draw_int (tc, 0, 1024);
  int  a    = hegel_draw_int (tc, 0, len);
  int  b    = hegel_draw_int (tc, a, len);
  bool want_typed = hegel_draw_bool (tc);
  u32  seed = (u32) hegel_draw_u64 (tc, 0, wide ? 0xffffffffull : 0xffffull);
  u8 * data = malloc ((size_t) len);
  char buf[128];

  HEGEL_ASSERT (data != NULL || len == 0, "malloc (%d) failed", len);
  if (len > 0) {
    int filled = hegel_draw_bytes (tc, len, len, data, len);
    HEGEL_ASSERT_EQ (filled, len, "hegel_draw_bytes filled a short buffer");
  }

  /* The typed first piece must contain every byte its type leaves out. */
  int skipped_end = wide ? (int) offsetof (struct boot_sector, percent_in_use) + 1
                         : (int) (offsetof (struct exfat_dentry, dentry.file.checksum)
                                  + sizeof (__le16));
  int type = CS_DEFAULT;
  if (want_typed && a >= skipped_end)
    type = wide ? CS_BOOT_SECTOR : CS_DIR_ENTRY;

  snprintf (buf, sizeof (buf), "%s len=%d cuts=%d,%d first type=%d seed=0x%x",
            wide ? "chksum32" : "chksum16", len, a, b, type, (unsigned) seed);
  hegel_note (tc, buf);

  if (wide) {
    u32 whole = exfat_calc_chksum32 (data, len, seed, type);
    u32 part  = exfat_calc_chksum32 (data, a, seed, type);
    part = exfat_calc_chksum32 (data + a, b - a, part, CS_DEFAULT);
    part = exfat_calc_chksum32 (data + b, len - b, part, CS_DEFAULT);
    HEGEL_ASSERT_EQ (part, whole, "chksum32 in three pieces differs from one call");
  } else {
    u16 whole = exfat_calc_chksum16 (data, len, (u16) seed, type);
    u16 part  = exfat_calc_chksum16 (data, a, (u16) seed, type);
    part = exfat_calc_chksum16 (data + a, b - a, part, CS_DEFAULT);
    part = exfat_calc_chksum16 (data + b, len - b, part, CS_DEFAULT);
    HEGEL_ASSERT_EQ (part, whole, "chksum16 in three pieces differs from one call");
  }

  free (data);
}

int main (void)
{
  hegel_run_test_n (prop_chksum_chains, 2000);
  return 0;
}
