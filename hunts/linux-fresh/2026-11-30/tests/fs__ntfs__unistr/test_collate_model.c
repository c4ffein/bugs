/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_collate_names()
** Property:  the result is the documented one: -1 / 0 / 1 by the first
**            (case-folded, when @ic) character that differs, else by length;
**            -EINVAL when @check_invalid and one of '"' '*' '<' '>' '?' is
**            among the name1 characters looked at.  And without
**            @check_invalid, swapping the names negates the result.
** Contract:  fs/ntfs/unistr.c:61-82 (kernel-doc: return values, the list of
**            invalid characters); fs/ntfs/dir.c:240-262 descends the
**            directory B+tree on this result, fs/ntfs/attrib.c:950-968 ends
**            an attribute search on it, so it has to be one total order.
** Inputs:    two names of 0..8 UTF-16 units, any unit values (on-disk names
**            are not validated), related more often than not (shared prefix,
**            case variants); an upcase table of 0..128 entries or 65536, as
**            $UpCase could hold (fs/ntfs/super.c:1497 loads it from disk),
**            in a heap block of exactly its size, as are the names.
** Would catch: a signed comparison of units >= 0x8000; the upcase bound
**            tested with <= (ASan: one entry past the table); the length
**            tie-break reversed; one side not folded; a read of
**            name1[name1_len] when the names have equal length (ASan); a
**            wrong entry in legal_ansi_char_array.
** Artifact risk: the model reports an invalid character by its unfolded
**            value, the kernel by the folded one inside the loop.  The
**            drawn tables never fold to or from one of the five characters
**            (hunt_draw_upcase), so the two agree; a table that did is a
**            case this test does not judge. */
#include "common.h"

static void test_collate_model (hegel_testcase *tc)
{
  uint32_t         uplen = hunt_draw_uplen (tc);
  uint16_t        *up = hunt_draw_upcase (tc, uplen);
  struct hunt_pair p = hunt_draw_name_pair (tc, up, uplen, 0, 8);
  bool             ic = hegel_draw_bool (tc);
  bool             check_invalid = hegel_draw_bool (tc);
  u32              icv = ic ? IGNORE_CASE : CASE_SENSITIVE;
  __le16          *ka, *kb, *kup;
  int              got, want, rev;
  char             note[96];

  hunt_note_units (tc, "name1", p.a, p.la);
  hunt_note_units (tc, "name2", p.b, p.lb);
  snprintf (note, sizeof note, "ic=%d check_invalid=%d upcase_len=%u",
            (int) ic, (int) check_invalid, (unsigned) uplen);
  hegel_note (tc, note);

  ka = hunt_exact_copy (p.a, p.la * sizeof (uint16_t));
  kb = hunt_exact_copy (p.b, p.lb * sizeof (uint16_t));
  kup = hunt_exact_copy (up, uplen * sizeof (uint16_t));

  got = ntfs_collate_names (ka, p.la, kb, p.lb, check_invalid, icv, kup, uplen);
  want = hunt_model_collate (p.a, p.la, p.b, p.lb, check_invalid, ic, up, uplen);
  HEGEL_ASSERT_EQ (got, want, "ntfs_collate_names against the documented order");

  if (!check_invalid) {
    rev = ntfs_collate_names (kb, p.lb, ka, p.la, false, icv, kup, uplen);
    HEGEL_ASSERT_EQ (rev, -got, "collate (name2, name1) must negate collate (name1, name2)");
  }

  free (ka);
  free (kb);
  free (kup);
}

int main (void)
{
  hegel_run_test_n (test_collate_model, 3000);
  return 0;
}
