/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strspn(), strcspn(), strpbrk()
** Property:  with "in the set" meaning "equal to one of the characters of the
**            set string before its NUL":
**              strspn (s, set)   the length of the longest prefix of s made
**                                only of characters in the set
**              strcspn (s, set)  the length of the longest prefix of s with
**                                no character in the set
**              strpbrk (s, set)  s + strcspn (s, set) when that character is
**                                not the terminator, else NULL
**            The terminator of s is never "in the set", and neither string is
**            read past its NUL (ASan, exact-size buffers)
** Contract:  lib/string.c:422, :441, :460 kernel-doc; the C standard's
**            functions.  Callers: lib/vsprintf.c:2224 (strspn (fmt,
**            "fnpPFcC")), kernel/params.c:445 (len = strcspn (val, ",")),
**            kernel/debug/kdb/kdb_main.c:512 (cp = strpbrk (symname, "+-"))
** Inputs:    s of length 0..40 and a set of 0..6 characters, both from a
**            small alphabet (so hits and misses are both common) that
**            includes bytes >= 0x80; every alignment
** Would catch: a byte >= 0x80 never matching because *p is passed to strchr
**            as a negative int; the empty set treated as "matches the
**            terminator" (strspn running past the end of s; strcspn or
**            strpbrk stopping at nothing); an off-by-one in the returned
**            length
** Artifact risk: none known */
#include "common.h"

static bool in_set (unsigned char ch, const char *set, size_t set_len)
{
  for (size_t i = 0; i < set_len; i++)
    if ((unsigned char) set[i] == ch)
      return true;
  return false;
}

static void prop_strspn_family (hegel_testcase *tc)
{
  size_t   len = hunt_draw_len (tc, 40);
  hunt_buf s = hunt_cstr_new (tc, len, true);
  size_t   set_len = (size_t) hegel_draw_int (tc, 0, 6);
  hunt_buf set = hunt_cstr_new (tc, set_len, true);
  size_t   want_spn = 0, want_cspn = 0, got;
  char *   r;
  char     note[100];

  while (want_spn < len && in_set ((unsigned char) s.p[want_spn], set.p, set_len))
    want_spn++;
  while (want_cspn < len && !in_set ((unsigned char) s.p[want_cspn], set.p, set_len))
    want_cspn++;

  snprintf (note, sizeof (note), "strlen (s)=%zu strlen (set)=%zu", len, set_len);
  hegel_note (tc, note);

  got = k_strspn (s.p, set.p);
  HEGEL_ASSERT_EQ (got, want_spn, "strspn, strlen (s)=%zu strlen (set)=%zu", len, set_len);

  got = k_strcspn (s.p, set.p);
  HEGEL_ASSERT_EQ (got, want_cspn, "strcspn, strlen (s)=%zu strlen (set)=%zu", len, set_len);

  r = k_strpbrk (s.p, set.p);
  if (want_cspn == len)
    HEGEL_ASSERT (r == NULL, "strpbrk returned s + %ld, no character of s is in the set",
                  (long) (r - s.p));
  else
    HEGEL_ASSERT (r == s.p + want_cspn, "strpbrk returned %s%ld, want s + %zu",
                  r ? "s + " : "NULL ", r ? (long) (r - s.p) : 0L, want_cspn);

  hunt_buf_free (&s);
  hunt_buf_free (&set);
}

int main (void)
{
  hegel_run_test_n (prop_strspn_family, 3000);
  return 0;
}
