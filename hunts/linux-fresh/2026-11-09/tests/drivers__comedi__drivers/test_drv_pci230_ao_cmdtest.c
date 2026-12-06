/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* amplc_pci230.c: pci230_ao_cmdtest (and pci230_ao_check_chanlist).
**
** Properties, for every cmd COMEDI_CMDTEST can deliver on the two boards
** with an AO subdevice (pci230, pci230+ with hardware version 1..4):
**  1. convergence (h10c_cmd.h): accepted cmds are unchanged, fixed cmds
**     settle when retested;
**  2. a TRIG_TIMER scan period that passed step 3 stays inside the range
**     step 3 enforces, [MAX_SPEED_AO, MIN_SPEED_AO] = [8000, 4294967295],
**     and step 4's rounding honours the flag: with CMDF_ROUND_UP the
**     fixed period is never shorter than the one asked for, with
**     CMDF_ROUND_DOWN never longer;
**  3. a chanlist with increasing channels and one range is accepted, and
**     one with a decreasing channel is rejected (the rules the check
**     states). */
#include "hegel_c.h"
#include "drivers/comedi/drivers/amplc_pci230.c"
#include "comedi_stubs.h"
#include "h10c_cmd.h"

static const unsigned int start_l[] = { TRIG_INT };
static const unsigned int scan_l[] = { TRIG_TIMER, TRIG_INT, TRIG_EXT };
static const unsigned int conv_l[] = { TRIG_NOW };
static const unsigned int end_l[] = { TRIG_COUNT };
static const unsigned int stop_l[] = { TRIG_COUNT, TRIG_NONE };
static const unsigned int *const likely_l[5] = { start_l, scan_l, conv_l, end_l, stop_l };
static const int n_likely_l[5] = { 1, 3, 1, 1, 2 };

static void test_ao_cmdtest (hegel_testcase *tc)
{
  static struct comedi_device dev;
  static struct comedi_subdevice s;
  static struct pci230_private priv;
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);
  bool plus = hegel_draw_bool (tc);
  const struct pci230_board *board = &pci230_boards[plus ? 0 : 2];
  priv.hwver = plus ? (unsigned short)hegel_draw_int (tc, 1, 4) : 0;
  dev.board_ptr = board;
  dev.private = &priv;
  s.device = &dev;
  s.n_chan = 2;
  s.range_table = &pci230_ao_range;
  s.len_chanlist = 2;
  s.subdev_flags = SDF_WRITABLE | SDF_GROUND | SDF_CMD_WRITE;

  struct h10c_chan_space cs = { 2, 2, 2 };
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, likely_l, n_likely_l);
  cmd.flags |= CMDF_WRITE;
  char msg[64];
  snprintf (msg, sizeof msg, "board=%s hwver=%u", board->name, priv.hwver);
  hegel_note (tc, msg);
  h10c_note_cmd (tc, "input", &cmd);

  /* property 2: one pass, then compare with the input */
  struct comedi_cmd one = cmd;
  int r1 = pci230_ao_cmdtest (&dev, &s, &one);
  if (r1 >= 4 && one.scan_begin_src == TRIG_TIMER) {
    unsigned int asked = cmd.scan_begin_arg;       /* passed step 3 unchanged */
    HEGEL_ASSERT (one.scan_begin_arg >= MAX_SPEED_AO,
                  "fixed scan period %u (from %u) below MAX_SPEED_AO", one.scan_begin_arg,
                  asked);
    if ((cmd.flags & CMDF_ROUND_MASK) == CMDF_ROUND_UP)
      HEGEL_ASSERT (one.scan_begin_arg >= asked,
                    "CMDF_ROUND_UP shortened the scan period: %u -> %u", asked,
                    one.scan_begin_arg);
    if ((cmd.flags & CMDF_ROUND_MASK) == CMDF_ROUND_DOWN)
      HEGEL_ASSERT (one.scan_begin_arg <= asked,
                    "CMDF_ROUND_DOWN lengthened the scan period: %u -> %u", asked,
                    one.scan_begin_arg);
  }

  h10c_check_convergence (tc, pci230_ao_cmdtest, &dev, &s, &cmd);

  /* property 3 */
  unsigned int rg = (unsigned int)hegel_draw_int (tc, 0, 1);
  unsigned int good[2] = { CR_PACK (0, rg, AREF_GROUND), CR_PACK (1, rg, AREF_GROUND) };
  unsigned int bad[2] = { CR_PACK (1, rg, AREF_GROUND), CR_PACK (0, rg, AREF_GROUND) };
  struct comedi_cmd c2;
  memset (&c2, 0, sizeof c2);
  c2.chanlist = good;
  c2.chanlist_len = 2;
  HEGEL_ASSERT (pci230_ao_check_chanlist (&dev, &s, &c2) == 0, "increasing chanlist rejected");
  c2.chanlist = bad;
  HEGEL_ASSERT (pci230_ao_check_chanlist (&dev, &s, &c2) != 0, "decreasing chanlist accepted");
}

int main (void)
{
  hegel_run_test_n (test_ao_cmdtest, 2000);
  return 0;
}
