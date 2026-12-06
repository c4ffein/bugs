/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strstr()  (and, through it, the word-comparing
**            memcmp of CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS)
** Property:  strstr (s1, s2) returns the first position of s1 at which s2
**            occurs, s1 itself when s2 is empty, NULL when it occurs
**            nowhere; it reads neither string past its NUL (ASan, exact-size
**            buffers)
** Contract:  lib/string.c:728 kernel-doc ("Find the first substring in a
**            %NUL terminated string"); the C standard's strstr.  Callers
**            advance through a string on its result: kernel/crash_reserve.c
**            :224 and :249 (p = strstr (p, name) ... p = strstr (p + 1,
**            name))
** Inputs:    s1 of length 0..40, mostly over a two-letter alphabet so that
**            partial and overlapping matches are common; s2 either a
**            substring of s1 (any start, any length, sometimes with its last
**            character changed) or 0..12 fresh characters — longer than 8 so
**            that memcmp takes its word loop, and sometimes longer than s1;
**            every alignment
** Would catch: a match at the very end of s1 missed (loop bound l1 >= l2 off
**            by one); a later occurrence returned instead of the first; a
**            needle longer than the haystack "found"; memcmp reading a word
**            that straddles s1's terminator
** Artifact risk: none known */
#include "common.h"

static void prop_strstr (hegel_testcase *tc)
{
  size_t   hl = hunt_draw_len (tc, 40);
  bool     two_letters = hegel_draw_int (tc, 0, 3) != 0;
  hunt_buf hay = hunt_buf_new (hl + 1, hunt_draw_off (tc));
  char *   tmp = hegel_alloc (tc, 64);
  size_t   nl;
  long     want, got;
  char *   r;
  char     note[100];

  if (two_letters)
    hunt_draw_ab (tc, hay.p, hl);
  else
    hunt_draw_chars (tc, hay.p, hl, true);
  hay.p[hl] = '\0';

  if (hegel_draw_bool (tc)) {
    /* a piece of the haystack */
    size_t start = hegel_draw_usize (tc, 0, hl);
    nl = hegel_draw_usize (tc, 0, hl - start);
    for (size_t i = 0; i < nl; i++)
      tmp[i] = hay.p[start + i];
    if (nl > 0 && hegel_draw_bool (tc))
      tmp[nl - 1] = two_letters ? (hegel_draw_bool (tc) ? 'b' : 'a')
                                : (char) hunt_draw_char (tc, true);
  } else {
    nl = (size_t) hegel_draw_int (tc, 0, 12);
    if (two_letters)
      hunt_draw_ab (tc, tmp, nl);
    else
      hunt_draw_chars (tc, tmp, nl, true);
  }
  hunt_buf needle = hunt_cstr_copy (tc, tmp, nl);

  want = hunt_find (hay.p, hl, needle.p, nl);
  snprintf (note, sizeof (note), "strlen (s1)=%zu strlen (s2)=%zu, first occurrence at %ld",
            hl, nl, want);
  hegel_note (tc, note);

  r = k_strstr (hay.p, needle.p);
  got = r ? (long) (r - hay.p) : -1;
  HEGEL_ASSERT (got == want,
                "strstr returned offset %ld, want %ld (-1: NULL); strlen (s1)=%zu strlen (s2)=%zu",
                got, want, hl, nl);

  hunt_buf_free (&hay);
  hunt_buf_free (&needle);
}

int main (void)
{
  hegel_run_test_n (prop_strstr, 3000);
  return 0;
}
