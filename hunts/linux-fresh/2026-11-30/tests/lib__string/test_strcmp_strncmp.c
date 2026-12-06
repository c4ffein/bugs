/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strcmp(), strncmp()  (the generic strcmp is the one
**            x86-64 uses: no __HAVE_ARCH_STRCMP in asm/string_64.h)
** Property:  strcmp (a, b) is negative, zero or positive as a sorts before,
**            equal to or after b, characters compared as unsigned char, the
**            comparison ending at the first difference or at the common NUL;
**            strncmp (a, b, count) is the same over at most count characters.
**            Neither reads past a terminator, and strncmp does not read
**            index count of arrays that have no terminator (ASan, exact size)
** Contract:  lib/string.c:255 and :278 kernel-doc ("@count: The maximum
**            number of bytes to compare"); the C standard's functions that
**            callers assume, e.g. str_has_prefix() / strstarts() in
**            include/linux/string.h:563 and :577 (strncmp (str, prefix,
**            strlen (prefix)) == 0), and every sorted-name lookup that uses
**            the sign; lib/tests/string_kunit.c:301, :331
** Inputs:    a of length 0..40 at any alignment; b = a prefix of a (0..all of
**            it) followed by 0..6 fresh characters, so equal strings, proper
**            prefixes and late differences are all common; a small alphabet
**            with bytes >= 0x80 (negative as plain char) or any bytes; count
**            around the common prefix length, anywhere, or SIZE_MAX; two
**            unterminated arrays of the same size compared over that size
** Would catch: a sign computed from signed chars (0x80 sorting before 'a');
**            strncmp comparing count + 1 characters or stopping one early;
**            a compare that runs past the common terminator
** Artifact risk: none known */
#include "common.h"

/* -1 / 0 / 1: the order of two NUL-terminated byte strings, looking at no
** more than `count` characters.  One byte at a time, unsigned. */
static int model_strncmp (const char *a, const char *b, size_t count)
{
  for (size_t i = 0; i < count; i++) {
    unsigned char x = (unsigned char) a[i], y = (unsigned char) b[i];
    if (x != y)
      return x < y ? -1 : 1;
    if (x == 0)
      return 0;
  }
  return 0;
}

static void prop_strcmp_strncmp (hegel_testcase *tc)
{
  bool     small_alphabet = hegel_draw_int (tc, 0, 3) != 0;
  size_t   la = hunt_draw_len (tc, 40);
  hunt_buf a = hunt_cstr_new (tc, la, small_alphabet);
  size_t   keep = hegel_draw_bool (tc) ? la : hegel_draw_usize (tc, 0, la);
  size_t   extra = (size_t) hegel_draw_int (tc, 0, 6);
  size_t   lb = keep + extra;
  hunt_buf b = hunt_buf_new (lb + 1, hunt_draw_off (tc));
  size_t   common, count;
  size_t   n = hunt_draw_len (tc, 24);
  hunt_buf u1 = hunt_buf_new (n, hunt_draw_off (tc));
  hunt_buf u2 = hunt_buf_new (n, hunt_draw_off (tc));
  int      want, got;
  char     note[120];

  for (size_t i = 0; i < keep; i++)
    b.p[i] = a.p[i];
  hunt_draw_chars (tc, b.p + keep, extra, small_alphabet);
  b.p[lb] = '\0';

  for (common = 0; common < la && common < lb && a.p[common] == b.p[common]; common++)
    ;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  count = common + (size_t) hegel_draw_int (tc, 0, 2); break;
  case 1:  count = hegel_draw_usize (tc, 0, (la > lb ? la : lb) + 8); break;
  default: count = SIZE_MAX; break;
  }

  hunt_draw_chars (tc, u1.p, n, small_alphabet);
  for (size_t i = 0; i < n; i++)
    u2.p[i] = u1.p[i];
  if (n > 0 && hegel_draw_bool (tc))
    u2.p[hegel_draw_usize (tc, 0, n - 1)] = (char) hunt_draw_char (tc, small_alphabet);

  snprintf (note, sizeof (note), "strlen (a)=%zu strlen (b)=%zu common prefix=%zu count=%zu",
            la, lb, common, count);
  hegel_note (tc, note);

  want = model_strncmp (a.p, b.p, SIZE_MAX);
  got = k_strcmp (a.p, b.p);
  HEGEL_ASSERT (hunt_sign (got) == want, "strcmp (a, b) = %d, want sign %d", got, want);
  got = k_strcmp (b.p, a.p);
  HEGEL_ASSERT (hunt_sign (got) == -want, "strcmp (b, a) = %d, want sign %d", got, -want);

  want = model_strncmp (a.p, b.p, count);
  got = k_strncmp (a.p, b.p, count);
  HEGEL_ASSERT (hunt_sign (got) == want, "strncmp (a, b, %zu) = %d, want sign %d",
                count, got, want);
  got = k_strncmp (b.p, a.p, count);
  HEGEL_ASSERT (hunt_sign (got) == -want, "strncmp (b, a, %zu) = %d, want sign %d",
                count, got, -want);

  /* Arrays of n non-NUL bytes without a terminator: only [0, n) is readable. */
  want = model_strncmp (u1.p, u2.p, n);
  got = k_strncmp (u1.p, u2.p, n);
  HEGEL_ASSERT (hunt_sign (got) == want,
                "strncmp over %zu unterminated bytes = %d, want sign %d", n, got, want);

  hunt_buf_free (&a);
  hunt_buf_free (&b);
  hunt_buf_free (&u1);
  hunt_buf_free (&u2);
}

int main (void)
{
  hegel_run_test_n (prop_strcmp_strncmp, 3000);
  return 0;
}
