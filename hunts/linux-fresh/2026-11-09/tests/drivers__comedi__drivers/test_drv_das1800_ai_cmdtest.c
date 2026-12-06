/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* das1800.c: das1800_ai_cmdtest (with das1800_ai_fixup_paced_timing /
** _burst_timing, das1800_ai_check_chanlist), using the real
** comedi_8254_cascade_ns_to_timer (comedi_8254.c compiled in).
**
** Properties, for every cmd COMEDI_CMDTEST can deliver on every board in
** das1800_boards[]:
**  1. convergence (h10c_cmd.h): accepted cmds are unchanged; a cmd fixed
**     at step 3/4 settles when its own output is retested.  (Burst mode
**     rounds convert_arg to whole microseconds; a board whose ai_speed is
**     not a whole microsecond must not bounce between step 3's minimum
**     and step 4's rounding.)
**  2. the start trigger argument follows its source, as in every comedi
**     driver: an accepted cmd with start_src TRIG_NOW has start_arg 0,
**     and with start_src TRIG_EXT (and no TRIG_EXT stop, whose polarity
**     must match) step 3 leaves start_arg alone;
**  3. once past step 3, a TRIG_TIMER convert_arg is >= the board's
**     ai_speed. */
#include "hegel_c.h"
#define H10C_WITH_8254_C
#include "drivers/comedi/drivers/comedi_8254.c"
#include "drivers/comedi/drivers/das1800.c"
#include "comedi_stubs.h"
#include "h10c_cmd.h"

static const unsigned int start_l[] = { TRIG_NOW, TRIG_EXT };
static const unsigned int scan_l[] = { TRIG_FOLLOW, TRIG_TIMER, TRIG_EXT };
static const unsigned int conv_l[] = { TRIG_TIMER, TRIG_EXT };
static const unsigned int end_l[] = { TRIG_COUNT };
static const unsigned int stop_l[] = { TRIG_COUNT, TRIG_EXT, TRIG_NONE };
static const unsigned int *const likely_l[5] = { start_l, scan_l, conv_l, end_l, stop_l };
static const int n_likely_l[5] = { 2, 3, 2, 1, 3 };

static void test_das1800_cmdtest (hegel_testcase *tc)
{
  static struct comedi_device dev;
  static struct comedi_subdevice s;
  static struct das1800_private priv;
  static struct comedi_8254 pacer;
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);
  h10c_pacer_init (&pacer, I8254_OSC_BASE_5MHZ);

  int b = hegel_draw_int (tc, 0, (int)ARRAY_SIZE (das1800_boards) - 1);
  const struct das1800_board *board = &das1800_boards[b];
  dev.board_ptr = board;
  dev.private = &priv;
  dev.pacer = &pacer;
  s.device = &dev;
  s.n_chan = (board->id == DAS1800_ID_HC) ? 64 : 256;
  s.range_table = board->is_01_series ? &das1801_ai_range : &das1802_ai_range;
  s.len_chanlist = s.n_chan;
  s.subdev_flags = SDF_READABLE | SDF_DIFF | SDF_GROUND | SDF_CMD_READ;

  struct h10c_chan_space cs = { (unsigned int)s.n_chan, (unsigned int)s.range_table->length,
                                16 };
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, likely_l, n_likely_l);
  char msg[64];
  snprintf (msg, sizeof msg, "board=%s ai_speed=%u", board->name, board->ai_speed);
  hegel_note (tc, msg);
  h10c_note_cmd (tc, "input", &cmd);

  /* property 2b: one pass */
  struct comedi_cmd one = cmd;
  int r1 = das1800_ai_cmdtest (&dev, &s, &one);
  if (r1 >= 3 && cmd.start_src == TRIG_EXT && cmd.stop_src != TRIG_EXT)
    HEGEL_ASSERT (one.start_arg == cmd.start_arg,
                  "step 3 rewrote a TRIG_EXT start_arg: %u -> %u", cmd.start_arg,
                  one.start_arg);

  int r = h10c_check_convergence (tc, das1800_ai_cmdtest, &dev, &s, &cmd);
  if (r == 0) {
    if (cmd.start_src == TRIG_NOW)
      HEGEL_ASSERT (cmd.start_arg == 0, "accepted TRIG_NOW cmd with start_arg %u",
                    cmd.start_arg);
  }
  if (r == 0 || r == 5) {
    if (cmd.convert_src == TRIG_TIMER)
      HEGEL_ASSERT (cmd.convert_arg >= board->ai_speed,
                    "fixed convert_arg %u below ai_speed %u", cmd.convert_arg,
                    board->ai_speed);
  }
}

int main (void)
{
  hegel_run_test_n (test_das1800_cmdtest, 2000);
  return 0;
}
