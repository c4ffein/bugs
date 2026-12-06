/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_are_names_equal(), ntfs_names_are_equal(),
**            ntfs_ucsncmp(), ntfs_ucsncasecmp(), ntfs_collate_names()
** Property:  for names without U+0000: both equality functions say "equal"
**            exactly when the names have the same length and the same
**            (case-folded, when @ic) characters; they agree with each other;
**            "equal" coincides with ntfs_collate_names() == 0; and for names
**            of one length the sign of ntfs_ucsncmp() / ntfs_ucsncasecmp()
**            is the collation result.  A CASE_SENSITIVE comparison does not
**            touch the upcase table (NULL is passed half of the time).
** Contract:  fs/ntfs/unistr.c:36-49 and 462-475 (kernel-doc of the two
**            equality functions, "upcase table (only if @ic ==
**            IGNORE_CASE)"); fs/ntfs/dir.c:153-270 tries the equality
**            function first and then collates the same pair, and its
**            comment at 268 ("this will never happen as the
**            ntfs_are_names_equal() call will have gotten a match") states
**            the coincidence this test checks; attrib.c:945-968 likewise.
** Inputs:    two related names of 0..8 nonzero UTF-16 units; an upcase
**            table of 0..128 or 65536 entries in which only U+0000 folds
**            to U+0000; all three in heap blocks of exactly their size.
** Would catch: the two duplicated equality functions drifting apart (the
**            `!s1_len` shortcut exists in one only); @ic tested the wrong
**            way round; one side not folded; an off-by-one against
**            upcase_size (ASan); a sign error for units >= 0x8000.
** Artifact risk: none known.  Names with an embedded U+0000 are left to
**            test_names_equal_embedded_nul.c, where the string compare
**            underneath stops early. */
#include "common.h"

static void test_names_equal (hegel_testcase *tc)
{
  uint32_t         uplen = hunt_draw_uplen (tc);
  uint16_t        *up = hunt_draw_upcase (tc, uplen);
  struct hunt_pair p = hunt_draw_name_pair (tc, up, uplen, 1, 8);
  bool             ic = hegel_draw_bool (tc);
  bool             no_table = !ic && hegel_draw_bool (tc);
  u32              icv = ic ? IGNORE_CASE : CASE_SENSITIVE;
  __le16          *ka, *kb, *kup;
  const __le16    *tab;
  u32              tablen;
  bool             want, got1, got2;
  int              order;
  uint32_t         i;
  char             note[96];

  hunt_note_units (tc, "s1", p.a, p.la);
  hunt_note_units (tc, "s2", p.b, p.lb);
  snprintf (note, sizeof note, "ic=%d upcase_len=%u table_passed=%d",
            (int) ic, (unsigned) uplen, (int) !no_table);
  hegel_note (tc, note);

  want = p.la == p.lb;
  for (i = 0; want && i < p.la; i++)
    if (hunt_fold (p.a[i], ic, up, uplen) != hunt_fold (p.b[i], ic, up, uplen))
      want = false;

  ka = hunt_exact_copy (p.a, p.la * sizeof (uint16_t));
  kb = hunt_exact_copy (p.b, p.lb * sizeof (uint16_t));
  kup = hunt_exact_copy (up, uplen * sizeof (uint16_t));
  tab = no_table ? NULL : kup;
  tablen = no_table ? 0 : uplen;

  got1 = ntfs_are_names_equal (ka, p.la, kb, p.lb, icv, tab, tablen);
  got2 = ntfs_names_are_equal (ka, p.la, kb, p.lb, icv, tab, tablen);
  HEGEL_ASSERT_EQ (got1, want, "ntfs_are_names_equal");
  HEGEL_ASSERT_EQ (got2, want, "ntfs_names_are_equal");

  order = ntfs_collate_names (ka, p.la, kb, p.lb, false, icv, tab, tablen);
  HEGEL_ASSERT_EQ (order == 0, want, "collation result %d against equality", order);

  if (p.la == p.lb) {
    int cmp = ic ? ntfs_ucsncasecmp (ka, kb, p.la, tab, tablen)
                 : ntfs_ucsncmp (ka, kb, p.la);

    HEGEL_ASSERT_EQ (hunt_sign (cmp), order, "string compare against collation");
  }

  free (ka);
  free (kb);
  free (kup);
}

int main (void)
{
  hegel_run_test_n (test_names_equal, 3000);
  return 0;
}
