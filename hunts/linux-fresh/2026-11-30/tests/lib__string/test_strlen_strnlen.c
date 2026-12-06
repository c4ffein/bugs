/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strlen(), strnlen()  (the generic strlen is the one
**            x86-64 uses: arch/x86/include/asm/string_64.h defines no
**            __HAVE_ARCH_STRLEN)
** Property:  strlen (s) is the index of the first NUL.  strnlen (s, count) is
**            min (strlen (s), count): it reads nothing after the NUL when
**            count is larger than the string, and nothing at or after
**            s + count when the first count bytes hold no NUL (ASan,
**            exact-size buffers, terminated and unterminated)
** Contract:  the C / POSIX functions of these names; include/linux/string.h
**            builds memtostr() and strtomem() on strnlen (src, sizeof (src))
**            for arrays that may have no terminator (:474, :430);
**            lib/tests/string_kunit.c:121, :145
** Inputs:    strings of length 0..72 (edges around 8 and 16) at every
**            alignment, characters 1..255; count around the length, anywhere
**            up to length + 40, or SIZE_MAX; unterminated arrays of 0..40
**            non-NUL bytes with count up to their size
** Would catch: a read of s[count]; a word-at-a-time rewrite that looks past
**            the terminator or past count; an off-by-one in the count loop
** Artifact risk: none known */
#include "common.h"

static void prop_strlen_strnlen (hegel_testcase *tc)
{
  size_t   len = hunt_draw_len (tc, 72);
  hunt_buf s = hunt_cstr_new (tc, len, hegel_draw_bool (tc));
  size_t   count, got;
  size_t   n = hunt_draw_len (tc, 40);
  hunt_buf u = hunt_buf_new (n, hunt_draw_off (tc));
  size_t   limit;

  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  count = len + (size_t) hegel_draw_int (tc, 0, 2); break;
  case 1:  count = hegel_draw_usize (tc, 0, len + 40); break;
  default: count = SIZE_MAX; break;
  }
  hunt_draw_chars (tc, u.p, n, false);
  limit = hegel_draw_bool (tc) ? n : hegel_draw_usize (tc, 0, n);

  got = k_strlen (s.p);
  HEGEL_ASSERT_EQ (got, len, "strlen of a %zu-character string", len);

  got = k_strnlen (s.p, count);
  HEGEL_ASSERT_EQ (got, len < count ? len : count, "strnlen (s, %zu), strlen (s) = %zu",
                   count, len);

  /* No terminator anywhere in the first `limit` bytes; the array ends at n. */
  got = k_strnlen (u.p, limit);
  HEGEL_ASSERT_EQ (got, limit, "strnlen (u, %zu) on %zu non-NUL bytes", limit, n);

  hunt_buf_free (&s);
  hunt_buf_free (&u);
}

int main (void)
{
  hegel_run_test_n (prop_strlen_strnlen, 2000);
  return 0;
}
