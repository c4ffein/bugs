/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_ucstonls(): the nls=utf8 fast path
**            against the NLS-table path, allocating mode
** Property:  a name of 7-bit ASCII characters converts the same way on both
**            paths: the same result (its length) and the same bytes.  This
**            includes the empty name.
** Contract:  fs/ntfs/unistr.c:321-323 ("On success the function returns the
**            number of bytes written to the output string *@outs (>= 0)"):
**            zero bytes is a success, and the NLS-table path returns 0 for
**            an empty name.  ASCII is the common subset of UTF-8 and ISO
**            8859-1, so the two paths have no reason to differ on it.
**            A zero ins_len reaches the function from disk: reparse.c:66-73
**            strips a trailing U+0000 from the target (`ulen--`) and
**            converts what is left, which is nothing when the target was
**            that one character; super.c:1816-1820 converts
**            value_length / 2 units of the volume label for any
**            value_length > 0, so a one-byte value gives zero.
** Inputs:    0..12 units in 0x01..0x7f, heap block of exactly ins_len
**            units; *@outs NULL and @outs_len 0, as namei.c:273 and
**            attrib.c:1025 call it.
** Would catch: one path refusing a name the other converts; a different
**            byte count or terminator placement between the paths.
** Expected:  red?  Reading the source: with ins_len 0 the allocating mode
**            sets ns_len = 0 * NLS_MAX_CHARSET_SIZE = 0; the utf8 path then
**            has o = 0 and takes `if (o >= ns_len)` (unistr.c:356) to
**            -ENAMETOOLONG, while the table path skips its loop and returns
**            0 with an empty string.  Minimal counterexample expected: the
**            empty name.
** Artifact risk: none from the build.  The verdict depends on reading
**            ">= 0" as covering the empty name; the callers that can pass
**            it treat the error as "no name" (super.c) or fail the readlink
**            (reparse.c), which is what makes the difference visible. */
#include "common.h"

static void test_ucstonls_ascii_paths (hegel_testcase *tc)
{
  int            len = hegel_draw_int (tc, 0, 12);
  uint16_t      *u = hegel_alloc (tc, ((size_t) len + 1) * sizeof (uint16_t));
  int            i, r_utf8, r_table;
  __le16        *ins;
  unsigned char *out_utf8 = NULL, *out_table = NULL;

  for (i = 0; i < len; i++)
    u[i] = (uint16_t) hegel_draw_int (tc, 0x01, 0x7f);
  hunt_note_units (tc, "name", u, (uint32_t) len);

  ins = hunt_exact_copy (u, (size_t) len * sizeof (uint16_t));

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the calls");
  hunt_alloc_reset (-1);
  r_table = ntfs_ucstonls (&hunt_vol_latin1, ins, len, &out_table, 0);
  r_utf8 = ntfs_ucstonls (&hunt_vol_utf8, ins, len, &out_utf8, 0);

  HEGEL_ASSERT_EQ (r_utf8, r_table,
                   "nls=utf8 result against the NLS-table result for %d ASCII units", len);
  HEGEL_ASSERT_EQ (r_table, len, "bytes for %d ASCII units", len);
  HEGEL_ASSERT (out_utf8 != NULL && out_table != NULL, "*outs is NULL after a success");
  HEGEL_ASSERT_BYTES_EQ (out_utf8, out_table, (size_t) len + 1, "name and terminator");
  for (i = 0; i < len; i++)
    HEGEL_ASSERT_EQ (out_table[i], u[i], "byte %d of the converted name", i);

  kfree (out_utf8);
  kfree (out_table);
  HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after kfree of both names");

  free (ins);
}

int main (void)
{
  hegel_run_test_n (test_ucstonls_ascii_paths, 1000);
  return 0;
}
