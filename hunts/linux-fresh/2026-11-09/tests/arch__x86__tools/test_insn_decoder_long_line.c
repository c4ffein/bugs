/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (robustness, insn_decoder_test's line parser): main() reads
** lines of up to BUFSIZE (768) characters, so a line "addr\t<k hex bytes>\t
** mnemonic" with any k that fits (here 1..40, i.e. at most 120 characters)
** is input it accepts.  Whatever the bytes, main must not touch memory out
** of bounds: it may warn that the decoder disagrees, but it must return
** (or exit through malformed_line) without an ASan report.
** Reading main(): `unsigned char insn_buff[16]` is filled by
** `insn_buff[nb++] = (unsigned char) b;` for every hex token before the
** second tab, with no check of nb against 16, so a 17th byte is written
** past the array (stack-buffer-overflow).  objdump never prints more than
** 15 bytes for one instruction, but objdump_reformat.awk concatenates
** continuation lines and drops "bad" ones, so the bound is not enforced
** anywhere on the way in.
** Expected: red for k >= 17 (ASan stack-buffer-overflow in main; shrinks
** to 17 bytes). */
#include "hegel_c.h"
#include "insn_dt.h"

static void test_decoder_long_line (hegel_testcase *tc)
{
  char input[256];
  size_t pos = 0;
  struct insn_dt_result r;
  int mode64 = HEGEL_DRAW_BOOL ();
  int k = hegel_draw_int (tc, 1, 40);
  int i;
  char kn[32];

  pos += (size_t) snprintf (input + pos, sizeof input - pos, "1000\t");
  for (i = 0; i < k; i++)
    pos += (size_t) snprintf (input + pos, sizeof input - pos, i ? " %02x" : "%02x",
                              hegel_draw_int (tc, 0, 255));
  pos += (size_t) snprintf (input + pos, sizeof input - pos, "\tinsn\n");
  snprintf (kn, sizeof kn, "%d hex bytes on the line", k);
  hegel_note (tc, kn);
  hegel_note (tc, input);

  if (!insn_dt_run (input, pos, mode64, &r)) {
    hegel_health_fail ("could not set up in-memory streams");
    return;
  }
  insn_dt_free (&r);
  /* Reaching here without an ASan report is the property; main's verdict
  ** on the instruction itself is not. */
  HEGEL_ASSERT (r.exited || r.ret == 0, "main returned %d", r.ret);
}

int main (void)
{
  hegel_run_test_n (test_decoder_long_line, 500);
  return 0;
}
