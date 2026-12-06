/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract, insn_sanity's input reader): an input file of m
** instruction lines (each 2..15 hex bytes separated by spaces, so the
** one-byte case of test_insn_read_next.c stays out) yields exactly m
** instructions from generate_insn before it returns <= 0, and the bytes of
** line j are what call j leaves in the buffer -- whether or not the last
** line ends in '\n' (`echo -n ... | insn_sanity -i -`, or an editor that
** drops the final newline).
** Reading read_next_insn: `if (tmp == NULL || feof(input_file)) return 0;`
** -- fgets sets EOF when it reads a last line that has no '\n', so that
** line is read into buf and then discarded.
** Expected: red when the last line has no newline (shrinks to m = 1, a
** two-byte line without '\n': 0 instructions read instead of 1). */
#include "hegel_c.h"

#define main insn_sanity_main
#include <insn_sanity.c>
#undef main

#include "insn_util.h"

#define MAX_LINES 5

static void test_read_last_line (hegel_testcase *tc)
{
  unsigned char want[MAX_LINES][MAX_INSN_SIZE];
  int klen[MAX_LINES];
  unsigned char got[MAX_INSN_SIZE * 2];
  char text[512];
  size_t pos = 0;
  FILE *f;
  int m = hegel_draw_int (tc, 1, MAX_LINES);
  int final_nl = HEGEL_DRAW_BOOL ();
  int i, j, ret, nread = 0, mismatch_line = -1;

  for (j = 0; j < m; j++) {
    klen[j] = hegel_draw_int (tc, 2, MAX_INSN_SIZE);
    for (i = 0; i < klen[j]; i++) {
      want[j][i] = (unsigned char) hegel_draw_int (tc, 0, 255);
      pos += (size_t) snprintf (text + pos, sizeof text - pos, i ? " %02x" : "%02x",
                                want[j][i]);
    }
    if (j < m - 1 || final_nl)
      text[pos++] = '\n';
  }
  text[pos] = '\0';
  hegel_note (tc, final_nl ? "last line ends in a newline" : "last line has no newline");
  hegel_note (tc, text);

  f = fmemopen (text, pos, "r");
  if (!f) {
    hegel_health_fail ("fmemopen failed");
    return;
  }
  input_file = f;
  for (;;) {
    memset (got, 0, sizeof got);
    ret = generate_insn (got);
    if (ret <= 0 || nread >= MAX_LINES + 1)
      break;
    if (nread < m && mismatch_line < 0 && memcmp (got, want[nread], (size_t) klen[nread]) != 0)
      mismatch_line = nread;
    nread++;
  }
  input_file = NULL;
  fclose (f);

  HEGEL_ASSERT (nread == m, "%d line(s) (final newline: %s) gave %d instruction(s)", m,
                final_nl ? "yes" : "no", nread);
  HEGEL_ASSERT (mismatch_line < 0, "line %d read back different bytes", mismatch_line);
}

int main (void)
{
  hegel_run_test_n (test_read_last_line, 500);
  return 0;
}
