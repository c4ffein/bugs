/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strchr(), strrchr(), strchrnul(), strnchr(),
**            strnchrnul()
** Property:  with f = the first and l = the last index i in 0..strlen (s)
**            (the terminator included) where s[i] == (char) c:
**              strchr      -> s + f, NULL if there is none
**              strrchr     -> s + l, NULL if there is none
**              strchrnul   -> s + f, s + strlen (s) if there is none
**              strnchr     -> s + f if f < count, else NULL
**              strnchrnul  -> s + min (strchrnul index, count)
**            None reads past the terminator, and the two counted functions
**            do not read s[count] of an unterminated array (ASan, exact size)
** Contract:  lib/string.c:303 and :375 ("the %NUL-terminator is considered
**            part of the string, and can be searched for"), :322 (strchrnul),
**            :340 (strnchrnul), :357 (strrchr); kbasename() in
**            include/linux/string.h:389 is strrchr (path, '/');
**            net/netfilter/xt_recent.c:600 calls strnchr (c, size, ':') on a
**            user buffer of size bytes; lib/vsprintf.c:2240 takes a length
**            from strchrnul (p, '@') - p, lib/bitmap-str.c:457 an end from
**            strnchrnul (start, buflen, '\n')
** Inputs:    strings of length 0..48 at every alignment, from a small
**            alphabet (matches are common, bytes >= 0x80 included) or any
**            bytes; c one of the string's characters, 0, or any byte, passed
**            as 0..255, sign-extended, or with bits above bit 7 set; count
**            0..length + 8 or SIZE_MAX; an unterminated array for the counted
**            functions
** Would catch: a high-bit character not found because of a signed compare;
**            c == 0 not finding the terminator; strnchr looking at s[count];
**            strrchr returning the first match; strnchrnul stepping over the
**            terminator
** Artifact risk: none known.  The kernel-doc of strnchrnul says "return a
**            pointer to the last character of the string" when c is not
**            found; the code, and this test, return s + count or the
**            terminator, which is what its callers use */
#include "common.h"

static void prop_strchr_family (hegel_testcase *tc)
{
  size_t   len = hunt_draw_len (tc, 48);
  hunt_buf s = hunt_cstr_new (tc, len, hegel_draw_int (tc, 0, 3) != 0);
  int      c, c_arg;
  size_t   count;
  size_t   n = hunt_draw_len (tc, 24);
  hunt_buf u = hunt_buf_new (n, hunt_draw_off (tc));
  long     first = -1, last = -1, ufirst = -1, got, want;
  size_t   nul_idx;
  char *   r;
  char     note[120];

  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  c = len > 0 ? (unsigned char) s.p[hegel_draw_usize (tc, 0, len - 1)] : 0; break;
  case 1:  c = 0; break;
  default: c = hegel_draw_int (tc, 1, 255); break;
  }
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  c_arg = c; break;
  case 1:  c_arg = (int) (signed char) c; break;
  default: c_arg = c | (hegel_draw_int (tc, 1, 0x7fff) << 8); break;
  }
  count = hegel_draw_bool (tc) ? hegel_draw_usize (tc, 0, len + 8) : SIZE_MAX;
  hunt_draw_chars (tc, u.p, n, true);

  for (size_t i = 0; i <= len; i++)
    if ((unsigned char) s.p[i] == c) {
      if (first < 0)
        first = (long) i;
      last = (long) i;
    }
  for (size_t i = 0; i < n; i++)
    if ((unsigned char) u.p[i] == c && ufirst < 0)
      ufirst = (long) i;
  nul_idx = first < 0 ? len : (size_t) first;   /* strchrnul's index */

  snprintf (note, sizeof (note), "len=%zu c=0x%02x passed as %d, count=%zu, first=%ld last=%ld",
            len, c, c_arg, count, first, last);
  hegel_note (tc, note);

  r = k_strchr (s.p, c_arg);
  got = r ? (long) (r - s.p) : -1;
  HEGEL_ASSERT (got == first, "strchr: got offset %ld, want %ld (-1: NULL)", got, first);

  r = k_strrchr (s.p, c_arg);
  got = r ? (long) (r - s.p) : -1;
  HEGEL_ASSERT (got == last, "strrchr: got offset %ld, want %ld (-1: NULL)", got, last);

  r = k_strchrnul (s.p, c_arg);
  HEGEL_ASSERT (r != NULL, "strchrnul returned NULL");
  got = (long) (r - s.p);
  HEGEL_ASSERT (got == (long) nul_idx, "strchrnul: got offset %ld, want %zu", got, nul_idx);

  r = k_strnchr (s.p, count, c_arg);
  got = r ? (long) (r - s.p) : -1;
  want = (first >= 0 && (size_t) first < count) ? first : -1;
  HEGEL_ASSERT (got == want, "strnchr (s, %zu, c): got offset %ld, want %ld (-1: NULL)",
                count, got, want);

  r = k_strnchrnul (s.p, count, c_arg);
  HEGEL_ASSERT (r != NULL, "strnchrnul returned NULL");
  got = (long) (r - s.p);
  want = (long) (nul_idx < count ? nul_idx : count);
  HEGEL_ASSERT (got == want, "strnchrnul (s, %zu, c): got offset %ld, want %ld",
                count, got, want);

  /* n non-NUL bytes and no terminator: only u[0..n) may be read.  (When c
  ** is 0 nothing matches: the array holds no NUL.) */
  r = k_strnchr (u.p, n, c_arg);
  got = r ? (long) (r - u.p) : -1;
  HEGEL_ASSERT (got == ufirst, "strnchr on %zu unterminated bytes: got offset %ld, want %ld",
                n, got, ufirst);

  r = k_strnchrnul (u.p, n, c_arg);
  HEGEL_ASSERT (r != NULL, "strnchrnul returned NULL");
  got = (long) (r - u.p);
  want = ufirst < 0 ? (long) n : ufirst;
  HEGEL_ASSERT (got == want, "strnchrnul on %zu unterminated bytes: got offset %ld, want %ld",
                n, got, want);

  hunt_buf_free (&s);
  hunt_buf_free (&u);
}

int main (void)
{
  hegel_run_test_n (prop_strchr_family, 3000);
  return 0;
}
