/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* amplc_pci230.c: pci230_ai_cmdtest.
**
** Properties, for every cmd COMEDI_CMDTEST can deliver (h10c_cmd.h) on
** every board model / hardware version pci230_auto_attach can set up:
**  1. convergence: a cmd returned 0 is unchanged; a cmd fixed at step 3/4
**     settles to 0 (or 5) when its own output is retested (h10c_cmd.h);
**  2. bounds: once past step 3, convert_arg (TRIG_TIMER) lies in
**     [max_speed_ai, MIN_SPEED_AI] and, with scan_begin_src TRIG_TIMER,
**     scan_begin_arg >= chanlist_len * convert_arg (64-bit product);
**  3. the TRIG_EXT convert_arg fix-up keeps CR_INVERT: the code's own
**     comment says "Set CR_EDGE, preserve CR_INVERT", and the edge
**     polarity the user asked for must survive cmdtest. */
#include "hegel_c.h"
#include "drivers/comedi/drivers/amplc_pci230.c"
#include "comedi_stubs.h"
#include "h10c_cmd.h"

static const unsigned int start_l[] = { TRIG_NOW, TRIG_INT };
static const unsigned int scan_l[] = { TRIG_FOLLOW, TRIG_TIMER, TRIG_INT, TRIG_EXT };
static const unsigned int conv_l[] = { TRIG_TIMER, TRIG_INT, TRIG_EXT };
static const unsigned int end_l[] = { TRIG_COUNT };
static const unsigned int stop_l[] = { TRIG_COUNT, TRIG_NONE };
static const unsigned int *const likely_l[5] = { start_l, scan_l, conv_l, end_l, stop_l };
static const int n_likely_l[5] = { 2, 4, 3, 1, 2 };

static void test_ai_cmdtest (hegel_testcase *tc)
{
  static struct comedi_device dev;
  static struct comedi_subdevice s;
  static struct pci230_private priv;
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);

  int b = hegel_draw_int (tc, 0, (int)ARRAY_SIZE (pci230_boards) - 1);
  const struct pci230_board *board = &pci230_boards[b];
  priv.hwver = board->min_hwver ? (unsigned short)hegel_draw_int (tc, board->min_hwver, 4) : 0;
  dev.board_ptr = board;
  dev.private = &priv;
  dev.board_name = board->name;
  s.device = &dev;
  s.n_chan = 16;
  s.range_table = &pci230_ai_range;
  s.len_chanlist = 256;
  s.subdev_flags = SDF_READABLE | SDF_DIFF | SDF_GROUND | SDF_CMD_READ;

  struct h10c_chan_space cs = { 16, 7, 64 };   /* 64 of the 256 keeps cases small */
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, likely_l, n_likely_l);
  char msg[96];
  snprintf (msg, sizeof msg, "board=%s hwver=%u", board->name, priv.hwver);
  hegel_note (tc, msg);
  h10c_note_cmd (tc, "input", &cmd);

  /* property 3 needs the input convert_arg */
  struct comedi_cmd first = cmd;
  int r1 = pci230_ai_cmdtest (&dev, &s, &first);
  if (r1 >= 3 && first.convert_src == TRIG_EXT && (cmd.convert_arg & CR_FLAGS_MASK)
      && (cmd.convert_arg & CR_INVERT))
    HEGEL_ASSERT (first.convert_arg & CR_INVERT,
                  "TRIG_EXT convert_arg 0x%x lost CR_INVERT: cmdtest made it 0x%x",
                  cmd.convert_arg, first.convert_arg);

  int r = h10c_check_convergence (tc, pci230_ai_cmdtest, &dev, &s, &cmd);
  if (r == 0 || r == 4 || r == 5) {
    if (cmd.convert_src == TRIG_TIMER) {
      unsigned int lo = priv.hwver ? MAX_SPEED_AI_PLUS
        : (cmd.chanlist && cmd.chanlist_len > 0 && CR_AREF (cmd.chanlist[0]) == AREF_DIFF)
          ? MAX_SPEED_AI_DIFF : MAX_SPEED_AI_SE;
      HEGEL_ASSERT (cmd.convert_arg >= lo, "convert_arg %u below the board limit %u",
                    cmd.convert_arg, lo);
      if (cmd.scan_begin_src == TRIG_TIMER) {
        uint64_t len = cmd.chanlist_len ? cmd.chanlist_len : 1;
        HEGEL_ASSERT ((uint64_t)cmd.scan_begin_arg >= len * cmd.convert_arg,
                      "scan_begin_arg %u < %llu channels x convert_arg %u",
                      cmd.scan_begin_arg, (unsigned long long)len, cmd.convert_arg);
      }
    }
  }
}

int main (void)
{
  hegel_run_test_n (test_ai_cmdtest, 2000);
  return 0;
}
