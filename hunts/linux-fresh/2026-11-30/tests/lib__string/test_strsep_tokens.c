/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strsep()
** Property:  calling strsep (&p, delims) until it returns NULL splits the
**            string at EVERY delimiter character: each call returns the
**            start of the next token, overwrites the delimiter that ends it
**            with a NUL and leaves p just after it (or NULL after the last
**            token); empty tokens are returned, not skipped; there are
**            exactly (number of delimiter characters in the input) + 1
**            tokens; no other byte of the string changes; once p is NULL,
**            strsep returns NULL and leaves p NULL
** Contract:  lib/string.c:479 kernel-doc ("strsep() updates @s to point after
**            the token, ready for the next call.  It returns empty tokens,
**            too, behaving exactly like the libc function of that name").
**            Callers loop on it: kernel/cpu.c:3299 `while ((s = strsep (&p,
**            ",")) != NULL)`, kernel/seccomp.c:2390, kernel/panic.c:1251
** Inputs:    a string of 0..40 characters and 0..4 delimiter characters, both
**            from a small alphabet (delimiters are frequent, adjacent ones
**            too, bytes >= 0x80 included), the string in an exact-size
**            writable buffer at any alignment
** Would catch: adjacent delimiters merged (an empty token lost); p left on
**            the delimiter instead of after it; a token cut at a
**            non-delimiter; a write outside the string; a read past its NUL
** Artifact risk: none known */
#include "common.h"

static bool is_delim (unsigned char ch, const char *delims, size_t n_delims)
{
  for (size_t i = 0; i < n_delims; i++)
    if ((unsigned char) delims[i] == ch)
      return true;
  return false;
}

static void prop_strsep (hegel_testcase *tc)
{
  size_t   len = hunt_draw_len (tc, 40);
  hunt_buf s = hunt_cstr_new (tc, len, true);
  size_t   n_delims = (size_t) hegel_draw_int (tc, 0, 4);
  hunt_buf delims = hunt_cstr_new (tc, n_delims, true);
  char *   orig = hegel_alloc (tc, len + 1);
  char *   p = s.p;
  size_t   cur = 0;             /* where the model says the next token starts */
  size_t   tokens = 0, n_delim_chars = 0;
  bool     done = false;
  char     note[100];

  for (size_t i = 0; i <= len; i++)
    orig[i] = s.p[i];
  for (size_t i = 0; i < len; i++)
    if (is_delim ((unsigned char) orig[i], delims.p, n_delims))
      n_delim_chars++;

  snprintf (note, sizeof (note), "strlen (s)=%zu, %zu delimiter(s), %zu delimiter character(s) in s",
            len, n_delims, n_delim_chars);
  hegel_note (tc, note);

  /* At most len + 1 tokens exist; one more round must see the end. */
  for (size_t turn = 0; turn <= len + 1 && !done; turn++) {
    size_t end = cur;           /* the model: scan to the next delimiter */
    char * tok;

    while (end < len && !is_delim ((unsigned char) orig[end], delims.p, n_delims))
      end++;

    tok = k_strsep (&p, delims.p);
    HEGEL_ASSERT (tok == s.p + cur, "token %zu starts at offset %ld, want %zu",
                  tokens, tok ? (long) (tok - s.p) : -1L, cur);
    tokens++;
    HEGEL_ASSERT (s.p[end] == '\0', "token %zu (offset %zu) is not terminated at offset %zu",
                  tokens - 1, cur, end);
    HEGEL_ASSERT (hunt_first_diff (s.p + cur, orig + cur, end - cur) < 0,
                  "the characters of token %zu (offsets %zu..%zu) changed", tokens - 1, cur, end);
    if (end < len) {
      HEGEL_ASSERT (p == s.p + end + 1, "after token %zu the cursor is at offset %ld, want %zu",
                    tokens - 1, p ? (long) (p - s.p) : -1L, end + 1);
      cur = end + 1;
    } else {
      HEGEL_ASSERT (p == NULL, "after the last token the cursor is not NULL (offset %ld)",
                    (long) (p - s.p));
      done = true;
    }
  }
  HEGEL_ASSERT (done, "strsep had not reached the end after %zu tokens of a %zu-character string",
                tokens, len);
  HEGEL_ASSERT_EQ (tokens, n_delim_chars + 1, "tokens vs delimiter characters + 1");

  /* Every delimiter became a NUL, nothing else changed, the NUL is still there. */
  for (size_t i = 0; i <= len; i++) {
    char want = (i < len && is_delim ((unsigned char) orig[i], delims.p, n_delims)) ? '\0' : orig[i];
    HEGEL_ASSERT (s.p[i] == want, "byte %zu of the string is 0x%02x, want 0x%02x",
                  i, (unsigned char) s.p[i], (unsigned char) want);
  }

  /* Exhausted: NULL in, NULL out. */
  HEGEL_ASSERT (k_strsep (&p, delims.p) == NULL, "strsep on a NULL cursor returned a token");
  HEGEL_ASSERT (p == NULL, "strsep on a NULL cursor changed it");

  hunt_buf_free (&s);
  hunt_buf_free (&delims);
}

int main (void)
{
  hegel_run_test_n (prop_strsep, 3000);
  return 0;
}
