/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* amplc_pci224.c: pci224_ao_cmdtest, with the real
** comedi_8254_cascade_ns_to_timer (comedi_8254.c compiled in).
**
** Properties, for every cmd COMEDI_CMDTEST can deliver on PCI224 and
** PCI234:
**  1. convergence (h10c_cmd.h): in particular a cmd the driver accepts
**     (returns 0) comes back unchanged — a cmdtest that edits an
**     argument must report it, or userspace runs a command it never saw;
**  2. once past step 3 with scan_begin_src TRIG_TIMER, the scan period
**     is >= max(MIN_SCAN_PERIOD, chanlist_len * CONVERT_PERIOD), the
**     bound step 3 enforces;
**  3. a TRIG_EXT trigger argument the driver accepted is "external
**     trigger 0" with at most the flags it allows (CR_EDGE, plus
**     CR_INVERT for scan_begin). */
#include "hegel_c.h"
#define H10C_WITH_8254_C
#include "drivers/comedi/drivers/comedi_8254.c"
#include "drivers/comedi/drivers/amplc_pci224.c"
#include "comedi_stubs.h"
#include "h10c_cmd.h"

static const unsigned int start_l[] = { TRIG_INT, TRIG_EXT };
static const unsigned int scan_l[] = { TRIG_TIMER, TRIG_EXT };
static const unsigned int conv_l[] = { TRIG_NOW };
static const unsigned int end_l[] = { TRIG_COUNT };
static const unsigned int stop_l[] = { TRIG_COUNT, TRIG_EXT, TRIG_NONE };
static const unsigned int *const likely_l[5] = { start_l, scan_l, conv_l, end_l, stop_l };
static const int n_likely_l[5] = { 2, 2, 1, 1, 3 };

static void test_pci224_cmdtest (hegel_testcase *tc)
{
  static struct comedi_device dev;
  static struct comedi_subdevice s;
  static struct pci224_private priv;
  static struct comedi_8254 pacer;
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);
  h10c_pacer_init (&pacer, I8254_OSC_BASE_10MHZ);

  int model = hegel_draw_int (tc, 0, 1);
  const struct pci224_board *board = &pci224_boards[model];
  dev.board_ptr = board;
  dev.private = &priv;
  dev.pacer = &pacer;
  s.device = &dev;
  s.n_chan = board->ao_chans;
  s.maxdata = (1 << board->ao_bits) - 1;
  s.range_table = board->ao_range;
  s.len_chanlist = s.n_chan;
  s.subdev_flags = SDF_WRITABLE | SDF_GROUND | SDF_CMD_WRITE;

  struct h10c_chan_space cs = { board->ao_chans, (unsigned int)board->ao_range->length,
                                board->ao_chans };
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, likely_l, n_likely_l);
  cmd.flags |= CMDF_WRITE;
  hegel_note (tc, board->name);
  h10c_note_cmd (tc, "input", &cmd);

  int r = h10c_check_convergence (tc, pci224_ao_cmdtest, &dev, &s, &cmd);
  if (r == 0 || r == 5) {
    if (cmd.scan_begin_src == TRIG_TIMER) {
      uint64_t lo = (uint64_t)cmd.chanlist_len * CONVERT_PERIOD;
      if (lo < MIN_SCAN_PERIOD)
        lo = MIN_SCAN_PERIOD;
      HEGEL_ASSERT (cmd.scan_begin_arg >= lo, "scan period %u below the minimum %llu",
                    cmd.scan_begin_arg, (unsigned long long)lo);
    }
    if (cmd.start_src == TRIG_EXT)
      HEGEL_ASSERT ((cmd.start_arg & ~CR_EDGE) == 0,
                    "accepted start_arg 0x%x is not external trigger 0 [+CR_EDGE]",
                    cmd.start_arg);
    if (cmd.scan_begin_src == TRIG_EXT)
      HEGEL_ASSERT ((cmd.scan_begin_arg & ~(CR_EDGE | CR_INVERT)) == 0,
                    "accepted scan_begin_arg 0x%x has a disallowed bit", cmd.scan_begin_arg);
    if (cmd.stop_src == TRIG_EXT)
      HEGEL_ASSERT ((cmd.stop_arg & ~CR_EDGE) == 0,
                    "accepted stop_arg 0x%x is not external trigger 0 [+CR_EDGE]",
                    cmd.stop_arg);
  }
}

int main (void)
{
  hegel_run_test_n (test_pci224_cmdtest, 2000);
  return 0;
}
