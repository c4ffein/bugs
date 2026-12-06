/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/ucs2_string.c  ucs2_strncmp()
** Property:  the sign of ucs2_strncmp (a, b, len) is the lexicographic order,
**            by unsigned 16-bit unit, of the two strings cut at their first
**            NUL or at len units, whichever comes first; swapping the
**            arguments flips the sign; a string equals itself; and no unit
**            is read past a string's NUL or past index len - 1.
** Contract:  the name: strncmp() for ucs2_char_t strings (the header
**            include/linux/ucs2_string.h:14 gives the prototype, there is no
**            kernel-doc), and the comment at lib/ucs2_string.c:95 ("implies
**            *b == 0": equal strings stop at their NUL).  No caller in
**            v7.4-rc2 outside the file; it is an exported symbol.
** Inputs:    a: 0..24 non-NUL units.  b: independent of a, equal to it, a
**            prefix of it, a with one unit redrawn, or a with units appended
**            (related pairs are what reaches the code past the first unit).
**            Each buffer either ends with a NUL or ends right after its
**            units; len is then at most the length of every unterminated
**            buffer (what a caller of strncmp must guarantee), and otherwise
**            anything up to SIZE_MAX.  Buffers are exactly that long.
** Would catch: units compared as signed 16-bit values (0x8000 and above
**            sorting below ASCII); a difference truncated to its low bits;
**            going on past a NUL shared by both strings; len off by one;
**            a len of 2^32 or more truncated.
** Artifact risk: none known.  The model is not the kernel's loop: it cuts
**            both strings to the units that take part, compares the common
**            part with memcmp on big-endian copies, and breaks a tie by
**            length (the shorter one continues with NUL, the lowest unit).
**            Only the sign is compared: -1 / 0 / 1 is what the code returns
**            but no text promises it. */
#include "common.h"

#define MAX_CHARS 24
#define MAX_EXTRA 4

static int sign_of (int v)
{
  return v < 0 ? -1 : v > 0 ? 1 : 0;
}

/* Order of a[0..na) and b[0..nb) limited to len units; na and nb count the
** units before each string's NUL (or before its buffer's end, in which case
** the caller made len <= that count). */
static int model_cmp (hegel_testcase *tc, const ucs2_char_t *a, size_t na,
                      const ucs2_char_t *b, size_t nb, size_t len)
{
  size_t ea = na < len ? na : len;                      /* units of a that take part */
  size_t eb = nb < len ? nb : len;
  size_t common = ea < eb ? ea : eb;
  unsigned char *ka = hegel_alloc (tc, 2 * common + 1);
  unsigned char *kb = hegel_alloc (tc, 2 * common + 1);
  int c;

  for (size_t i = 0; i < common; i++) {
    ka[2 * i] = (unsigned char) (a[i] >> 8);
    ka[2 * i + 1] = (unsigned char) (a[i] & 0xff);
    kb[2 * i] = (unsigned char) (b[i] >> 8);
    kb[2 * i + 1] = (unsigned char) (b[i] & 0xff);
  }
  c = memcmp (ka, kb, 2 * common);
  if (c != 0)
    return sign_of (c);
  if (ea == eb)
    return 0;
  return ea < eb ? -1 : 1;
}

static void test_strncmp (hegel_testcase *tc)
{
  size_t na = hegel_draw_usize (tc, 0, MAX_CHARS);
  ucs2_char_t *a = hegel_alloc (tc, (MAX_CHARS + MAX_EXTRA + 1) * sizeof *a);
  ucs2_char_t *b = hegel_alloc (tc, (MAX_CHARS + MAX_EXTRA + 1) * sizeof *b);
  size_t nb;

  for (size_t i = 0; i < na; i++)
    a[i] = gen_char (tc);

  switch (hegel_draw_int (tc, 0, 4)) {
  case 0:                                               /* unrelated */
    nb = hegel_draw_usize (tc, 0, MAX_CHARS);
    for (size_t i = 0; i < nb; i++)
      b[i] = gen_char (tc);
    break;
  case 1:                                               /* equal */
    nb = na;
    memcpy (b, a, na * sizeof *a);
    break;
  case 2:                                               /* a prefix of a */
    nb = hegel_draw_usize (tc, 0, na);
    memcpy (b, a, nb * sizeof *a);
    break;
  case 3:                                               /* one unit redrawn */
    nb = na;
    memcpy (b, a, na * sizeof *a);
    if (na > 0) {
      size_t k = hegel_draw_usize (tc, 0, na - 1);      /* index first, then the unit */

      b[k] = gen_char (tc);
    }
    break;
  default:                                              /* a, then more */
    nb = na + hegel_draw_usize (tc, 1, MAX_EXTRA);
    memcpy (b, a, na * sizeof *a);
    for (size_t i = na; i < nb; i++)
      b[i] = gen_char (tc);
    break;
  }

  bool a_terminated = hegel_draw_bool (tc);
  bool b_terminated = hegel_draw_bool (tc);
  size_t len;

  if (a_terminated && b_terminated) {
    size_t longest = na > nb ? na : nb;

    switch (hegel_draw_int (tc, 0, 2)) {
    case 0:
      len = hegel_draw_usize (tc, 0, longest + 2);
      break;
    case 1:
      len = SIZE_MAX;
      break;
    default:
      len = hegel_draw_usize (tc, 0, SIZE_MAX);
      break;
    }
  } else {
    size_t bound = SIZE_MAX;

    if (!a_terminated)
      bound = na;
    if (!b_terminated && nb < bound)
      bound = nb;
    len = hegel_draw_bool (tc) ? bound : hegel_draw_usize (tc, 0, bound);
  }

  char note[200];
  snprintf (note, sizeof note, "na=%zu%s nb=%zu%s len=%zu",
            na, a_terminated ? "+NUL" : "", nb, b_terminated ? "+NUL" : "", len);
  hegel_note (tc, note);

  int expect = model_cmp (tc, a, na, b, nb, len);

  /* a[na] and b[nb] are 0 (hegel_alloc zeroes), so the +1 unit is the NUL */
  ucs2_char_t *ga = guard_dup (a, (na + (a_terminated ? 1 : 0)) * sizeof *a);
  ucs2_char_t *gb = guard_dup (b, (nb + (b_terminated ? 1 : 0)) * sizeof *b);

  int ab = ucs2_strncmp (ga, gb, len);
  int ba = ucs2_strncmp (gb, ga, len);
  int aa = ucs2_strncmp (ga, ga, len);

  HEGEL_ASSERT_EQ (sign_of (ab), expect, "ucs2_strncmp (a, b, %zu) returned %d", len, ab);
  HEGEL_ASSERT_EQ (sign_of (ba), -expect, "ucs2_strncmp (b, a, %zu) returned %d", len, ba);
  HEGEL_ASSERT_EQ (aa, 0, "ucs2_strncmp (a, a, %zu)", len);

  guard_free (gb);
  guard_free (ga);
}

int main (void)
{
  hegel_run_test_n (test_strncmp, 3000);
  return 0;
}
