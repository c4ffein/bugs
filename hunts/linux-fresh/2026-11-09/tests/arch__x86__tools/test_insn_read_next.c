/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract, insn_sanity's input reader): with `insn_sanity -i
** file`, each line of the file is one instruction, written as k >= 1 hex
** bytes separated by single spaces (k <= 15) and ending in '\n' -- the
** format insn_sanity's own dump_stream prints for reproduction.  For such
** a line, generate_insn / read_next_insn must
**   - return > 0 (main() stops reading at the first return <= 0), and
**   - leave the line's k bytes in insn_buff[0..k-1].
** Reading read_next_insn: the loop breaks at the first byte not followed
** by ' ' and returns that index i, i.e. k - 1, not k.  A one-byte line
** ("c3\n", "90\n") therefore returns 0 and main() treats it as end of
** input: the instruction and every line after it are never checked.
** Expected: red at k = 1 (shrinks to a single one-byte line). */
#include "hegel_c.h"

#define main insn_sanity_main
#include <insn_sanity.c>
#undef main

#include "insn_util.h"

static void test_read_next (hegel_testcase *tc)
{
  unsigned char want[MAX_INSN_SIZE];
  unsigned char got[MAX_INSN_SIZE * 2];
  char line[64];
  size_t pos = 0;
  FILE *f;
  int k = hegel_draw_int (tc, 1, MAX_INSN_SIZE);
  int i, ret, same = 1, bad = -1;

  for (i = 0; i < k; i++) {
    want[i] = (unsigned char) hegel_draw_int (tc, 0, 255);
    pos += (size_t) snprintf (line + pos, sizeof line - pos, i ? " %02x" : "%02x", want[i]);
  }
  line[pos++] = '\n';
  line[pos] = '\0';
  hegel_note (tc, line);

  f = fmemopen (line, pos, "r");
  if (!f) {
    hegel_health_fail ("fmemopen failed");
    return;
  }
  memset (got, 0, sizeof got);
  input_file = f;
  ret = generate_insn (got);
  input_file = NULL;
  fclose (f);

  for (i = 0; i < k; i++)
    if (got[i] != want[i] && same) {
      same = 0;
      bad = i;
    }
  HEGEL_ASSERT (ret > 0, "a line of %d byte(s) made generate_insn return %d (= end of input)",
                k, ret);
  HEGEL_ASSERT (same, "byte %d: read %02x, line has %02x", bad, got[bad < 0 ? 0 : bad],
                want[bad < 0 ? 0 : bad]);
}

int main (void)
{
  hegel_run_test_n (test_read_next, 500);
  return 0;
}
