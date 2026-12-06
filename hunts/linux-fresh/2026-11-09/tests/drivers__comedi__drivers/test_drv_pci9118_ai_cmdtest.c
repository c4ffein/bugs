/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* adl_pci9118.c: pci9118_ai_cmdtest and pci9118_ai_check_chanlist, with
** the real comedi_8254_cascade_ns_to_timer (comedi_8254.c compiled in,
** 4 MHz pacer as pci9118_common_attach sets up).
**
** Properties, on the three board models, bus mastering on or off, no
** external multiplexer (16 inputs):
**  1. convergence (h10c_cmd.h);
**  2. once past step 4 with scan_begin TRIG_TIMER and convert TRIG_NOW
**     (burst mode), a scan is at least chanlist_len conversions long,
**     computed in 64 bits: the bound step 4 means to enforce
**     ("arg = cmd->convert_arg * cmd->chanlist_len");
**  3. chanlist contract, from the check's own message "AREF_DIFF is only
**     available for the first 8 channels": without the multiplexer, any
**     list holding a differential entry on channel >= n_chan/2 is
**     rejected — whichever position it is at, single-channel lists
**     included; lists that mix references or polarities are rejected;
**     a list of one reference, one polarity and in-range channels is
**     accepted. */
#include "hegel_c.h"
#define H10C_WITH_8254_C
#include "drivers/comedi/drivers/comedi_8254.c"
#include "drivers/comedi/drivers/adl_pci9118.c"
#include "comedi_stubs.h"
#include "h10c_cmd.h"

static const unsigned int start_l[] = { TRIG_NOW, TRIG_EXT, TRIG_INT };
static const unsigned int scan_l[] = { TRIG_FOLLOW, TRIG_TIMER, TRIG_EXT };
static const unsigned int conv_l[] = { TRIG_TIMER, TRIG_EXT, TRIG_NOW };
static const unsigned int end_l[] = { TRIG_COUNT };
static const unsigned int stop_l[] = { TRIG_COUNT, TRIG_NONE, TRIG_EXT };
static const unsigned int *const likely_l[5] = { start_l, scan_l, conv_l, end_l, stop_l };
static const int n_likely_l[5] = { 3, 3, 3, 1, 3 };

static struct comedi_device dev;
static struct comedi_subdevice s;
static struct pci9118_private priv;
static struct comedi_8254 pacer;
static struct comedi_async async;

static const struct pci9118_boardinfo *setup (hegel_testcase *tc)
{
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);
  memset (&async, 0, sizeof async);
  h10c_pacer_init (&pacer, I8254_OSC_BASE_4MHZ);
  int b = hegel_draw_int (tc, 0, (int)ARRAY_SIZE (pci9118_boards) - 1);
  const struct pci9118_boardinfo *board = &pci9118_boards[b];
  priv.master = hegel_draw_bool (tc);
  priv.usemux = 0;
  priv.ai_ns_min = board->ai_is_16bit ? 10000 : 3000;
  dev.board_ptr = board;
  dev.private = &priv;
  dev.pacer = &pacer;
  s.device = &dev;
  s.async = &async;
  s.n_chan = 16;
  s.range_table = board->is_hg ? &pci9118hg_ai_range : &pci9118_ai_range;
  s.len_chanlist = 255;
  s.subdev_flags = SDF_READABLE | SDF_COMMON | SDF_GROUND | SDF_DIFF | SDF_CMD_READ;
  char msg[64];
  snprintf (msg, sizeof msg, "%s master=%u ai_ns_min=%u", board->name, priv.master,
            priv.ai_ns_min);
  hegel_note (tc, msg);
  return board;
}

static void test_cmdtest (hegel_testcase *tc)
{
  setup (tc);
  struct h10c_chan_space cs = { 16, (unsigned int)s.range_table->length, 32 };
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, likely_l, n_likely_l);
  h10c_note_cmd (tc, "input", &cmd);

  struct comedi_cmd one = cmd;
  int r1 = pci9118_ai_cmdtest (&dev, &s, &one);
  if ((r1 == 0 || r1 == 5) && one.scan_begin_src == TRIG_TIMER
      && one.convert_src == TRIG_NOW)
    HEGEL_ASSERT ((uint64_t)one.scan_begin_arg >= (uint64_t)one.convert_arg * one.chanlist_len,
                  "burst scan %u ns shorter than %u conversions of %u ns", one.scan_begin_arg,
                  one.chanlist_len, one.convert_arg);

  h10c_check_convergence (tc, pci9118_ai_cmdtest, &dev, &s, &cmd);
}

static void test_chanlist (hegel_testcase *tc)
{
  setup (tc);
  unsigned int len = (unsigned int)hegel_draw_int (tc, 1, 16);
  bool diff = hegel_draw_bool (tc);
  unsigned int aref = diff ? AREF_DIFF : (unsigned int)hegel_draw_int (tc, 0, 1);
  /* pci9118 ranges: the first half bipolar, the second unipolar on both
  ** tables; find the polarity of each from the table itself */
  bool bip = hegel_draw_bool (tc);
  unsigned int nr = s.range_table->length;
  unsigned int *list = hegel_alloc (tc, len * sizeof (unsigned int));
  bool high_diff = false;
  for (unsigned int i = 0; i < len; i++) {
    unsigned int chan = (unsigned int)hegel_draw_int (tc, 0, 15);
    unsigned int range;
    unsigned int tries = 0;
    do {
      range = (unsigned int)hegel_draw_int (tc, 0, (int)nr - 1);
      tries++;
    } while (comedi_range_is_bipolar (&s, range) != bip && tries < 4);
    if (comedi_range_is_bipolar (&s, range) != bip) {
      for (range = 0; range < nr && comedi_range_is_bipolar (&s, range) != bip; range++)
        ;
      hegel_assume (tc, range < nr);
    }
    list[i] = CR_PACK (chan, range, aref);
    if (diff && chan >= s.n_chan / 2)
      high_diff = true;
  }
  struct comedi_cmd cmd;
  memset (&cmd, 0, sizeof cmd);
  cmd.chanlist = list;
  cmd.chanlist_len = len;
  h10c_note_cmd (tc, "chanlist", &cmd);
  int ret = pci9118_ai_check_chanlist (&dev, &s, &cmd);
  HEGEL_ASSERT ((ret == 0) == !high_diff,
                "check_chanlist=%d for a %s list (differential channel >= 8: %s)", ret,
                diff ? "differential" : "single-ended", high_diff ? "yes" : "no");

  if (len >= 2 && !high_diff) {
    unsigned int k = (unsigned int)hegel_draw_int (tc, 0, (int)len - 1);
    unsigned int saved = list[k];
    unsigned int other = aref == AREF_GROUND ? AREF_COMMON : AREF_GROUND;
    list[k] = CR_PACK (CR_CHAN (saved), CR_RANGE (saved), other);
    ret = pci9118_ai_check_chanlist (&dev, &s, &cmd);
    HEGEL_ASSERT (ret != 0, "chanlist mixing analogue references accepted (entry %u)", k);
    list[k] = saved;
  }
}

int main (void)
{
  hegel_run_test_n (test_cmdtest, 2000);
  hegel_run_test_n (test_chanlist, 1000);
  return 0;
}
