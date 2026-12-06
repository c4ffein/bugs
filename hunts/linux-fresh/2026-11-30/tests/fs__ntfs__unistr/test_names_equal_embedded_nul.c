/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_are_names_equal(), ntfs_names_are_equal()
** Property:  a CASE_SENSITIVE comparison returns true exactly when the two
**            counted names are identical: same length, same units, U+0000
**            included.
** Contract:  fs/ntfs/unistr.c:46-47 and 472-473 ("return 'true' (1) if the
**            names are identical, or 'false' (0) if they are not
**            identical"); the names are counted (a length comes with each),
**            not terminated.  ntfs_collate_names() on the same pair does
**            compare every unit, and dir.c:153-270 / attrib.c:945-968 use
**            the two functions on the same pair as if they agreed.
** Inputs:    two names of 0..5 units over the alphabet {0, 1, 2}: equal,
**            different in one place, or of different length.  Names with
**            U+0000 inside cannot come from a path (a dentry name has
**            none) but can sit on disk: attribute names and attribute-list
**            entry names are compared with each other at
**            fs/ntfs/attrib.c:1351 and 1389 with both sides read from the
**            volume.
** Would catch: the comparison underneath (ntfs_ucsncmp) ending at the first
**            U+0000, so that {0, 1} and {0, 2} are reported identical.
** Expected:  red?  Reading the source, ntfs_ucsncmp() breaks out of its
**            loop at `if (!c1)` (unistr.c:147), and both equality functions
**            are built on it.
** Artifact risk: none from the build.  Whether it matters is a judgement:
**            only a damaged or crafted volume has such names, and the same
**            early stop is in ntfs-3g's library.  The kernel-doc sentence
**            is what the test holds the code to. */
#include "common.h"

static void test_names_equal_embedded_nul (hegel_testcase *tc)
{
  uint16_t a[6] = { 0 }, b[6] = { 0 };
  uint32_t la, lb, i;
  int      mode;
  __le16  *ka, *kb;
  bool     want, got1, got2;

  la = (uint32_t) hegel_draw_int (tc, 0, 5);
  for (i = 0; i < la; i++)
    a[i] = (uint16_t) hegel_draw_int (tc, 0, 2);

  mode = hegel_draw_int (tc, 0, 2);
  lb = la;
  memcpy (b, a, sizeof a);
  if (mode == 1 && la > 0) {            /* one place redrawn */
    int at = hegel_draw_int (tc, 0, (int) la - 1);

    b[at] = (uint16_t) hegel_draw_int (tc, 0, 2);
  } else if (mode == 2) {               /* another length, same start */
    lb = (uint32_t) hegel_draw_int (tc, 0, 5);
    for (i = la; i < lb; i++)
      b[i] = (uint16_t) hegel_draw_int (tc, 0, 2);
  }

  hunt_note_units (tc, "s1", a, la);
  hunt_note_units (tc, "s2", b, lb);

  want = la == lb && memcmp (a, b, la * sizeof (uint16_t)) == 0;

  ka = hunt_exact_copy (a, la * sizeof (uint16_t));
  kb = hunt_exact_copy (b, lb * sizeof (uint16_t));

  got1 = ntfs_are_names_equal (ka, la, kb, lb, CASE_SENSITIVE, NULL, 0);
  got2 = ntfs_names_are_equal (ka, la, kb, lb, CASE_SENSITIVE, NULL, 0);
  HEGEL_ASSERT_EQ (got1, want, "ntfs_are_names_equal on counted names");
  HEGEL_ASSERT_EQ (got2, want, "ntfs_names_are_equal on counted names");

  free (ka);
  free (kb);
}

int main (void)
{
  hegel_run_test_n (test_names_equal_embedded_nul, 2000);
  return 0;
}
