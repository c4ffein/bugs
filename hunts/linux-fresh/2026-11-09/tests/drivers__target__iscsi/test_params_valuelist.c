/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* iscsi_check_valuelist_for_support (static, reached by including the
** .c): it splits both comma lists in place and must put every comma back.
** Model, for drawn lists over a small alphabet (empty tokens included):
**   - the result is the first proposer token that equals some acceptor
**     token, as a pointer into the proposer buffer at that token, with the
**     token NUL-terminated there; NULL when no token matches;
**   - the acceptor string (the parameter's value) is unchanged afterwards;
**   - the proposer string is unchanged except, on a match, the comma right
**     after the returned token (if any) which now holds the NUL.
** Strings live in exact-size heap blocks (ASan). */
#include "iscsi_params_harness.h"

static const char *const g_tok[] = { "CRC32C", "None", "CHAP", "", "a", "CRC32", "NoneX" };

static char *draw_list (hegel_testcase *tc)
{
  char tmp[256] = "";
  int n = hegel_draw_int (tc, 1, 6);
  for (int i = 0; i < n; i++) {
    if (i)
      strcat (tmp, ",");
    strcat (tmp, g_tok[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (g_tok) - 1)]);
  }
  char *s = malloc (strlen (tmp) + 1);
  strcpy (s, tmp);
  return s;
}

static bool in_list (const char *list, const char *tok, size_t tl)
{
  const char *s = list;
  for (;;) {
    size_t n = strcspn (s, ",");
    if (n == tl && !strncmp (s, tok, tl))
      return true;
    if (!s[n])
      return false;
    s += n + 1;
  }
}

static void test_valuelist (hegel_testcase *tc)
{
  char *acc = draw_list (tc);
  char *prop = draw_list (tc);
  size_t plen = strlen (prop);
  char *acc0 = strdup (acc), *prop0 = strdup (prop);
  char note[160];
  snprintf (note, sizeof note, "acceptor \"%s\" proposer \"%s\"", acc, prop);
  hegel_note (tc, note);

  /* model: first proposer token present in the acceptor list */
  const char *want = NULL;
  size_t want_len = 0;
  for (const char *s = prop0;;) {
    size_t n = strcspn (s, ",");
    if (in_list (acc0, s, n)) {
      want = s;
      want_len = n;
      break;
    }
    if (!s[n])
      break;
    s += n + 1;
  }

  struct iscsi_param param = { 0 };
  param.name = "HeaderDigest";
  param.value = acc;
  char *got = iscsi_check_valuelist_for_support (&param, prop);

  HEGEL_ASSERT (strcmp (acc, acc0) == 0, "acceptor list changed: \"%s\" -> \"%s\"", acc0, acc);
  if (!want) {
    HEGEL_ASSERT (got == NULL, "no common value but returned \"%s\"", got);
    HEGEL_ASSERT (memcmp (prop, prop0, plen + 1) == 0, "proposer list not restored");
  } else {
    size_t off = (size_t) (want - prop0);
    HEGEL_ASSERT (got == prop + off, "returned token at offset %td, model offset %zu",
                  got ? got - prop : (ptrdiff_t) -1, off);
    HEGEL_ASSERT (strlen (got) == want_len && !strncmp (got, want, want_len),
                  "returned \"%s\", model \"%.*s\"", got, (int) want_len, want);
    for (size_t i = 0; i <= plen; i++) {
      if (i == off + want_len && prop0[i] == ',')
        continue;
      HEGEL_ASSERT (prop[i] == prop0[i], "proposer byte %zu changed ('%c' -> '%c')", i,
                    prop0[i] ? prop0[i] : '0', prop[i] ? prop[i] : '0');
    }
  }
  free (acc); free (prop); free (acc0); free (prop0);
}

int main (void)
{
  hegel_run_test_n (test_valuelist, 2000);
  return 0;
}
