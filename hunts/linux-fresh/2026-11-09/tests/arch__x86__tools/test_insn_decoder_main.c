/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (differential, end to end through insn_decoder_test's main):
** feed main() objdump_reformat.awk-style input -- "addr\t<hex bytes>\t
** mnemonic" lines, with "<symbol>:" lines between them -- made of 1..8
** instructions from insn_model.h (encodings whose length is certain), in
** 32- or 64-bit mode (-n / -y).  main must
**   - return 0 without calling exit (no malformed line),
**   - print no warning on stderr (the decoder agreed with every length),
**   - print "success: Decoded and checked <m> instructions" on stdout,
**     where m is the number of instruction lines.
** Expected: green (the line parser and the decoder both agree with the
** model; a red names a line in the note). */
#include "hegel_c.h"
#include "insn_dt.h"
#include "insn_model.h"

#define MAX_INSNS 8

static void test_decoder_main (hegel_testcase *tc)
{
  char input[2048];
  char hex[64], want[96];
  size_t pos = 0;
  struct insn_dt_result r;
  struct insn_model m;
  int mode64 = HEGEL_DRAW_BOOL ();
  int n = hegel_draw_int (tc, 1, MAX_INSNS);
  int i, ok_out, no_err;
  unsigned long addr = mode64 ? 0xffffffff81000000UL : 0xc1000000UL;
  char errsnip[200];

  for (i = 0; i < n; i++) {
    if (HEGEL_DRAW_BOOL ())
      pos += (size_t) snprintf (input + pos, sizeof input - pos, "<sym_%d>:\n", i);
    insn_model_draw (tc, mode64, &m);
    insn_model_hex (m.bytes, m.len, hex, sizeof hex);
    pos += (size_t) snprintf (input + pos, sizeof input - pos, "%lx\t%s\tinsn%d\n", addr, hex,
                              m.kind);
    addr += (unsigned long) m.len;
  }
  hegel_note (tc, mode64 ? "mode 64 (-y)" : "mode 32 (-n)");
  hegel_note (tc, input);

  if (!insn_dt_run (input, pos, mode64, &r)) {
    hegel_health_fail ("could not set up in-memory streams");
    return;
  }
  snprintf (want, sizeof want, "success: Decoded and checked %d instructions", n);
  ok_out = r.out != NULL && strstr (r.out, want) != NULL;
  no_err = r.errlen == 0;
  snprintf (errsnip, sizeof errsnip, "%s", r.err ? r.err : "");
  insn_dt_free (&r);

  HEGEL_ASSERT (!r.exited, "main called exit(%d)", r.code);
  HEGEL_ASSERT (r.ret == 0, "main returned %d", r.ret);
  HEGEL_ASSERT (no_err, "stderr: %s", errsnip);
  HEGEL_ASSERT (ok_out, "no \"%s\" on stdout", want);
}

int main (void)
{
  hegel_run_test_n (test_decoder_main, 1000);
  return 0;
}
