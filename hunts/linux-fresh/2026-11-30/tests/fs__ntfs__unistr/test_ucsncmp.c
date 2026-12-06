/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_ucsncmp(), ntfs_ucsncasecmp()
** Property:  they are strncmp() for little-endian 16-bit strings: the sign
**            of the result orders the first @n units (case-folded for the
**            second function), a U+0000 ends a string, and neither string
**            is read past its terminator nor past @n units.
** Contract:  fs/ntfs/unistr.c:121-134 and 153-170 (kernel-doc: "Compare the
**            first @n characters", "less than, equal to, or greater than
**            zero if @s1 (or the first @n Unicode characters thereof) is
**            found, respectively, to be less than, to match, or be greater
**            than @s2").
** Inputs:    either two terminated strings of 0..6 nonzero units, each in a
**            heap block that ends right after its U+0000, with any @n in
**            0..10 (so @n may exceed both blocks); or two unterminated
**            blocks of exactly @n units.  Upcase table of 0..128 or 65536
**            entries in which U+0000 folds to itself and nothing else folds
**            to it (a table without that property would move the end of
**            every string; the in-tree callers pass counted names and never
**            rely on the terminator).
** Would catch: a read past the terminator when @n is larger than the
**            string (ASan); a read of unit @n (ASan); a signed 16-bit
**            compare (units >= 0x8000 ordered before ASCII); the folded
**            and unfolded values mixed up in ntfs_ucsncasecmp.
** Artifact risk: none known. */
#include "common.h"

/* strncmp over 16-bit units, strings given by their length (the unit at
** index len and beyond counts as the terminator). */
static int model_ncmp (const uint16_t *a, uint32_t la, const uint16_t *b, uint32_t lb,
                       size_t n, bool ic, const uint16_t *up, uint32_t uplen)
{
  size_t i;

  for (i = 0; i < n; i++) {
    uint16_t x = i < la ? hunt_fold (a[i], ic, up, uplen) : 0;
    uint16_t y = i < lb ? hunt_fold (b[i], ic, up, uplen) : 0;

    if (x != y)
      return x < y ? -1 : 1;
    if (x == 0)
      return 0;
  }
  return 0;
}

static void test_ucsncmp (hegel_testcase *tc)
{
  uint32_t         uplen = hunt_draw_uplen (tc);
  uint16_t        *up = hunt_draw_upcase (tc, uplen);
  struct hunt_pair p = hunt_draw_name_pair (tc, up, uplen, 1, 6);
  bool             ic = hegel_draw_bool (tc);
  bool             terminated = hegel_draw_bool (tc);
  size_t           n;
  __le16          *ka, *kb, *kup;
  int              got, want;
  char             note[96];

  if (terminated) {
    /* hegel_alloc zeroes, and the pair has one spare unit after each name:
    ** a[la] and b[lb] are the terminators. */
    n = (size_t) hegel_draw_int (tc, 0, 10);
    ka = hunt_exact_copy (p.a, ((size_t) p.la + 1) * sizeof (uint16_t));
    kb = hunt_exact_copy (p.b, ((size_t) p.lb + 1) * sizeof (uint16_t));
  } else {
    /* two blocks of exactly n units, no terminator */
    n = p.la < p.lb ? p.la : p.lb;
    p.la = (uint32_t) n;
    p.lb = (uint32_t) n;
    ka = hunt_exact_copy (p.a, n * sizeof (uint16_t));
    kb = hunt_exact_copy (p.b, n * sizeof (uint16_t));
  }
  kup = hunt_exact_copy (up, uplen * sizeof (uint16_t));

  hunt_note_units (tc, "s1", p.a, p.la);
  hunt_note_units (tc, "s2", p.b, p.lb);
  snprintf (note, sizeof note, "n=%zu ic=%d terminated=%d upcase_len=%u",
            n, (int) ic, (int) terminated, (unsigned) uplen);
  hegel_note (tc, note);

  got = ic ? ntfs_ucsncasecmp (ka, kb, n, kup, uplen) : ntfs_ucsncmp (ka, kb, n);
  want = model_ncmp (p.a, p.la, p.b, p.lb, n, ic, up, uplen);
  HEGEL_ASSERT_EQ (hunt_sign (got), want, "sign of the compare, n=%zu", n);

  free (ka);
  free (kb);
  free (kup);
}

int main (void)
{
  hegel_run_test_n (test_ucsncmp, 3000);
  return 0;
}
