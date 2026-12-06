/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* ni_labpc_common.c: labpc_ai_cmdtest (labpc_adc_timing,
** labpc_ai_scan_mode, labpc_ai_check_chanlist), on the boards of
** ni_labpc.c (compiled in for its labpc_boards[] table), with the real
** comedi_8254_cascade_ns_to_timer (comedi_8254.c compiled in).
**
** Properties:
**  1. convergence (h10c_cmd.h) of labpc_ai_cmdtest on every board, with
**     a 2 MHz pacer as labpc_common_attach sets up;
**  2. chanlist contract: the hardware scans one channel, one channel
**     repeatedly, down from n-1 to 0, or — only where
**     labpc_boardinfo.ai_scan_up says the board "can auto scan up in ai
**     channels" — up from 0 to n-1, all entries with one range and one
**     reference.  Lists of the supported shapes are accepted, a scan-up
**     list on a board without ai_scan_up is rejected (on lab-pc+ the
**     CMD6 register holding SCANUP does not exist: labpc_setup_cmd6_reg
**     returns early, so the hardware would scan the other way), and a
**     list with one mismatched range is rejected. */
#include "hegel_c.h"
#define H10C_WITH_8254_C
#include "drivers/comedi/drivers/comedi_8254.c"
#include "drivers/comedi/drivers/ni_labpc_common.c"
#include "drivers/comedi/drivers/ni_labpc.c"
#include "comedi_stubs.h"
#include "h10c_cmd.h"

static const unsigned int start_l[] = { TRIG_NOW, TRIG_EXT };
static const unsigned int scan_l[] = { TRIG_TIMER, TRIG_FOLLOW, TRIG_EXT };
static const unsigned int conv_l[] = { TRIG_TIMER, TRIG_EXT };
static const unsigned int end_l[] = { TRIG_COUNT };
static const unsigned int stop_l[] = { TRIG_COUNT, TRIG_NONE, TRIG_EXT };
static const unsigned int *const likely_l[5] = { start_l, scan_l, conv_l, end_l, stop_l };
static const int n_likely_l[5] = { 2, 3, 2, 1, 3 };

/* a board of ni_labpc.c's labpc_boards[] (lab-pc-1200, -1200ai, lab-pc+) */
static const struct labpc_boardinfo *draw_board (hegel_testcase *tc)
{
  int b = hegel_draw_int (tc, 0, (int)ARRAY_SIZE (labpc_boards) - 1);
  hegel_note (tc, labpc_boards[b].name);
  return &labpc_boards[b];
}

static struct comedi_device dev;
static struct comedi_subdevice s;
static struct labpc_private priv;
static struct comedi_8254 pacer;

static void setup (const struct labpc_boardinfo *board)
{
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);
  h10c_pacer_init (&pacer, I8254_OSC_BASE_2MHZ);
  dev.board_ptr = board;
  dev.private = &priv;
  dev.pacer = &pacer;
  s.device = &dev;
  s.n_chan = 8;
  s.len_chanlist = 8;
  s.range_table = board->is_labpc1200 ? &range_labpc_1200_ai : &range_labpc_plus_ai;
  s.subdev_flags = SDF_READABLE | SDF_GROUND | SDF_COMMON | SDF_DIFF | SDF_CMD_READ;
}

static void test_convergence (hegel_testcase *tc)
{
  const struct labpc_boardinfo *board = draw_board (tc);
  setup (board);
  struct h10c_chan_space cs = { 8, (unsigned int)s.range_table->length, 8 };
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, likely_l, n_likely_l);
  h10c_note_cmd (tc, "input", &cmd);
  h10c_check_convergence (tc, labpc_ai_cmdtest, &dev, &s, &cmd);
}

static void test_chanlist (hegel_testcase *tc)
{
  const struct labpc_boardinfo *board = draw_board (tc);
  setup (board);
  int shape = hegel_draw_int (tc, 0, 3);      /* single, interval, down, up */
  unsigned int len = shape == 0 ? 1 : (unsigned int)hegel_draw_int (tc, 2, 8);
  unsigned int c0 = (unsigned int)hegel_draw_int (tc, 0, 7);
  unsigned int range = (unsigned int)hegel_draw_int (tc, 0, s.range_table->length - 1);
  unsigned int aref = (unsigned int)hegel_draw_int (tc, 0, 2);
  unsigned int *list = hegel_alloc (tc, len * sizeof (unsigned int));
  for (unsigned int i = 0; i < len; i++) {
    unsigned int chan = shape <= 1 ? c0 : shape == 2 ? len - 1 - i : i;
    list[i] = CR_PACK (chan, range, aref);
  }
  struct comedi_cmd cmd;
  memset (&cmd, 0, sizeof cmd);
  cmd.chanlist = list;
  cmd.chanlist_len = len;
  static const char *const names[] = { "single", "interval", "down", "up" };
  char msg[96];
  snprintf (msg, sizeof msg, "%s len=%u c0=%u range=%u aref=%u ai_scan_up=%u", names[shape],
            len, c0, range, aref, board->ai_scan_up);
  hegel_note (tc, msg);

  int ret = labpc_ai_check_chanlist (&dev, &s, &cmd);
  bool supported = shape != 3 || board->ai_scan_up;
  HEGEL_ASSERT ((ret == 0) == supported, "%s scan on %s: check_chanlist=%d, expected %s",
                names[shape], board->name, ret, supported ? "accept" : "reject");

  if (len >= 2) {
    unsigned int k = (unsigned int)hegel_draw_int (tc, 1, (int)len - 1);
    unsigned int other = (range + 1) % s.range_table->length;
    list[k] = CR_PACK (CR_CHAN (list[k]), other, aref);
    ret = labpc_ai_check_chanlist (&dev, &s, &cmd);
    HEGEL_ASSERT (ret != 0, "chanlist with two ranges accepted (entry %u)", k);
  }
}

int main (void)
{
  hegel_run_test_n (test_convergence, 2000);
  hegel_run_test_n (test_chanlist, 1000);
  return 0;
}
