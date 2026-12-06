/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strcasecmp(), strncasecmp()  (with lib/ctype.c's
**            _ctype table behind tolower())
** Property:  both order two strings by their case-folded characters,
**            compared as unsigned char, ending at the first difference or the
**            common NUL; strncasecmp looks at no more than len characters.
**            The two implementations agree: strncasecmp (a, b, SIZE_MAX) and
**            strcasecmp (a, b) have the same sign.  ASCII letters fold as
**            'A'..'Z' -> 'a'..'z' whatever the table says.  Neither reads
**            past a terminator, and strncasecmp does not read index len of
**            arrays without one (ASan, exact size)
** Contract:  lib/string.c:35 kernel-doc ("Case insensitive, length-limited
**            string comparison", "@len: the maximum number of characters to
**            compare"); POSIX strcasecmp / strncasecmp; callers test the
**            result against 0: kernel/audit.c:1781 (strcasecmp (str, "off")),
**            kernel/bpf/inode.c:713 (strncasecmp (name, prefix, pfx_len));
**            lib/tests/string_kunit.c:374, :399
** Inputs:    a of length 0..40; b = a prefix of a with the case of some
**            letters flipped, then 0..6 fresh characters; an alphabet of
**            ASCII letters in both cases, the characters adjacent to the
**            letter ranges ('@', '[', '`', '{'), and bytes >= 0x80 including
**            Latin-1 pairs the kernel folds (0xc0/0xe0), letters without a
**            partner (0xdf, 0xff) and the non-letters 0xd7 / 0xf7; len
**            around the common prefix, anywhere, or SIZE_MAX
** Would catch: the two functions disagreeing on a high-bit character (one
**            reads through plain char, the other through unsigned char); '@'
**            or '[' folded as letters; strncasecmp comparing len + 1
**            characters; a prefix reported equal to a longer string
** Artifact risk: bytes >= 0x80 are folded by the kernel's own tolower() in
**            the model too (the model is independent in its loop and in its
**            ASCII folding, not in the Latin-1 table).  libc's <ctype.h> is
**            never included */
#include "common.h"

static unsigned char model_fold (unsigned char ch)
{
  if (ch >= 'A' && ch <= 'Z')
    return (unsigned char) (ch + ('a' - 'A'));
  if (ch < 0x80)
    return ch;
  return tolower (ch);                  /* the kernel's Latin-1 folding */
}

static int model_strncasecmp (const char *a, const char *b, size_t count)
{
  for (size_t i = 0; i < count; i++) {
    unsigned char x = model_fold ((unsigned char) a[i]);
    unsigned char y = model_fold ((unsigned char) b[i]);
    if (x != y)
      return x < y ? -1 : 1;
    if (x == 0)
      return 0;
  }
  return 0;
}

static void prop_strcasecmp (hegel_testcase *tc)
{
  size_t   la = hunt_draw_len (tc, 40);
  hunt_buf a = hunt_cstr_new (tc, la, true);
  size_t   keep = hegel_draw_bool (tc) ? la : hegel_draw_usize (tc, 0, la);
  size_t   extra = (size_t) hegel_draw_int (tc, 0, 6);
  size_t   lb = keep + extra;
  hunt_buf b = hunt_buf_new (lb + 1, hunt_draw_off (tc));
  size_t   count;
  size_t   n = hunt_draw_len (tc, 24);
  hunt_buf u1 = hunt_buf_new (n, hunt_draw_off (tc));
  hunt_buf u2 = hunt_buf_new (n, hunt_draw_off (tc));
  int      want, got, got_n;
  char     note[120];

  for (size_t i = 0; i < keep; i++) {
    unsigned char ch = (unsigned char) a.p[i];
    if (hegel_draw_bool (tc))
      ch = islower (ch) ? toupper (ch) : tolower (ch);  /* the kernel's macros */
    b.p[i] = (char) ch;
  }
  hunt_draw_chars (tc, b.p + keep, extra, true);
  b.p[lb] = '\0';

  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  count = keep + (size_t) hegel_draw_int (tc, 0, 2); break;
  case 1:  count = hegel_draw_usize (tc, 0, (la > lb ? la : lb) + 8); break;
  default: count = SIZE_MAX; break;
  }

  hunt_draw_chars (tc, u1.p, n, true);
  for (size_t i = 0; i < n; i++) {
    unsigned char ch = (unsigned char) u1.p[i];
    if (hegel_draw_bool (tc))
      ch = islower (ch) ? toupper (ch) : tolower (ch);
    u2.p[i] = (char) ch;
  }

  snprintf (note, sizeof (note), "strlen (a)=%zu strlen (b)=%zu shared prefix=%zu count=%zu",
            la, lb, keep, count);
  hegel_note (tc, note);

  want = model_strncasecmp (a.p, b.p, SIZE_MAX);
  got = k_strcasecmp (a.p, b.p);
  HEGEL_ASSERT (hunt_sign (got) == want, "strcasecmp (a, b) = %d, want sign %d", got, want);
  got_n = k_strncasecmp (a.p, b.p, SIZE_MAX);
  HEGEL_ASSERT (hunt_sign (got_n) == hunt_sign (got),
                "strncasecmp (a, b, SIZE_MAX) = %d but strcasecmp (a, b) = %d", got_n, got);
  got = k_strcasecmp (b.p, a.p);
  HEGEL_ASSERT (hunt_sign (got) == -want, "strcasecmp (b, a) = %d, want sign %d", got, -want);

  want = model_strncasecmp (a.p, b.p, count);
  got = k_strncasecmp (a.p, b.p, count);
  HEGEL_ASSERT (hunt_sign (got) == want, "strncasecmp (a, b, %zu) = %d, want sign %d",
                count, got, want);

  /* Arrays of n bytes without a terminator: only [0, n) is readable.  A
  ** flipped letter can become NUL only if toupper() maps to 0, which no
  ** entry of the table does (the smallest lower-case code is 'a'). */
  want = model_strncasecmp (u1.p, u2.p, n);
  got = k_strncasecmp (u1.p, u2.p, n);
  HEGEL_ASSERT (hunt_sign (got) == want,
                "strncasecmp over %zu unterminated bytes = %d, want sign %d", n, got, want);

  hunt_buf_free (&a);
  hunt_buf_free (&b);
  hunt_buf_free (&u1);
  hunt_buf_free (&u2);
}

int main (void)
{
  hegel_run_test_n (prop_strcasecmp, 3000);
  return 0;
}
