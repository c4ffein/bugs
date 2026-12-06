/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* perf_hdr__split_argv is the argv-splitting logic of tui__header_window
** (header.c): count the '\n' in the memstream buffer -> argc, allocate
** argc+1 pointers, split the buffer into lines in place.  Upstream then does
** BUG_ON(i != argc + 1) and ui__list_menu(argc, argv).
**
** Properties on an arbitrary NUL-terminated buffer:
**  - the BUG_ON invariant: out_i == argc + 1 (a reached BUG_ON is a crash);
**  - argc == number of '\n' in the original;
**  - argv[0..argc-1] are the argc lines, none containing '\n', and
**    reassembling them with '\n' separators reproduces the original text up
**    to the last '\n';
**  - argv[argc] points at the tail after the final '\n' (what ui__list_menu
**    treats as entry argc, never written by argv_write but still indexed);
**  - no read/write outside the buffer (ASan).
** The bytes are drawn binary-safe except NUL (the buffer is a C string). */
#include "perf_repro.h"
#include "hegel_c.h"

static void test_split (hegel_testcase *tc)
{
  int n = hegel_draw_int (tc, 0, 200);
  char *ptr = hegel_alloc (tc, (size_t) n + 1);
  int newlines = 0;
  for (int i = 0; i < n; i++) {
    /* bytes 1..255, biased so '\n' is common */
    int c = hegel_draw_int (tc, 0, 6) == 0 ? '\n' : hegel_draw_int (tc, 1, 255);
    if (c == '\n') newlines++;
    ptr[i] = (char) c;
  }
  ptr[n] = 0;

  /* keep an untouched copy: split_argv rewrites '\n' -> '\0' */
  char *orig = hegel_alloc (tc, (size_t) n + 1);
  memcpy (orig, ptr, (size_t) n + 1);

  char note[64];
  snprintf (note, sizeof note, "len=%d newlines=%d", n, newlines);
  hegel_note (tc, note);

  int argc = -1, out_i = -2;
  char **argv = perf_hdr__split_argv (ptr, &argc, &out_i);
  HEGEL_ASSERT (argv != NULL, "calloc failed in the harness");

  HEGEL_ASSERT (argc == newlines, "argc=%d, buffer has %d newlines", argc, newlines);
  HEGEL_ASSERT (out_i == argc + 1, "BUG_ON would fire: i=%d, argc+1=%d", out_i, argc + 1);

  /* reassemble lines argv[0..argc-1] and compare with orig up to last '\n' */
  int pos = 0;
  for (int k = 0; k < argc; k++) {
    const char *line = argv[k];
    size_t ll = strlen (line);
    for (size_t j = 0; j < ll; j++)
      HEGEL_ASSERT (line[j] != '\n', "line %d still contains '\\n'", k);
    HEGEL_ASSERT (memcmp (line, orig + pos, ll) == 0, "line %d mismatches original", k);
    HEGEL_ASSERT (orig[pos + (int) ll] == '\n', "line %d not newline-terminated in original", k);
    pos += (int) ll + 1;
  }
  /* argv[argc] is the tail after the final '\n' (or the whole buffer if none) */
  HEGEL_ASSERT (argv[argc] == ptr + pos, "argv[argc] not at the trailing segment");
  HEGEL_ASSERT (strcmp (argv[argc], orig + pos) == 0, "trailing segment mismatches");

  free (argv);
}

int main (void)
{
  hegel_run_test_n (test_split, 1500);
  return 0;
}
