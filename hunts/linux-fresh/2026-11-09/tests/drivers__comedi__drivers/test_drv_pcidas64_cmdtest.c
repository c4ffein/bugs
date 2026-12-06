/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* cb_pcidas64.c: ai_cmdtest (with check_adc_timing, get_divisor,
** cb_pcidas64_ai_check_chanlist) and ao_cmdtest.
**
** Properties, for every cmd COMEDI_CMDTEST can deliver on every board of
** pcidas64_boards[] (AI chanlists up to 64 of the 0x2000 allowed, enough
** to reach every arithmetic edge):
**  1. AI timing invariants once past step 3, from check_adc_timing's own
**     contract ("rounds desired timing to an achievable time"): the
**     periods are multiples of TIMER_BASE (25 ns, 40 MHz master clock),
**     convert_arg is within [ai_speed rounded, (max_counter_value + 3) x
**     25] on 60xx/64xx boards, and with both triggers TRIG_TIMER a scan
**     is at least chanlist_len conversions long, computed in 64 bits —
**     an achievable time is one the 24-bit counters can actually make,
**     not a wrapped 32-bit product;
**  2. AI and AO convergence (h10c_cmd.h);
**  3. AO: an accepted TRIG_TIMER scan period is a multiple of TIMER_BASE
**     whose divisor fits the counter (get_ao_divisor <= max_counter_value
**     and >= 0, i.e. the period is at least 2 x 25 ns). */
#include "hegel_c.h"
#include "drivers/comedi/drivers/cb_pcidas64.c"
#include "comedi_stubs.h"
#include "h10c_cmd.h"

static const unsigned int ai_start[] = { TRIG_NOW, TRIG_EXT };
static const unsigned int ai_scan[] = { TRIG_TIMER, TRIG_FOLLOW, TRIG_OTHER };
static const unsigned int ai_conv[] = { TRIG_TIMER, TRIG_EXT, TRIG_NOW };
static const unsigned int ai_end[] = { TRIG_COUNT };
static const unsigned int ai_stop[] = { TRIG_COUNT, TRIG_EXT, TRIG_NONE };
static const unsigned int *const ai_l[5] = { ai_start, ai_scan, ai_conv, ai_end, ai_stop };
static const int ai_n[5] = { 2, 3, 3, 1, 3 };
static const unsigned int ao_start[] = { TRIG_INT, TRIG_EXT };
static const unsigned int ao_scan[] = { TRIG_TIMER, TRIG_EXT };
static const unsigned int ao_conv[] = { TRIG_NOW };
static const unsigned int ao_stop[] = { TRIG_NONE };
static const unsigned int *const ao_l[5] = { ao_start, ao_scan, ao_conv, ai_end, ao_stop };
static const int ao_n[5] = { 2, 2, 1, 1, 1 };

static struct comedi_device dev;
static struct comedi_subdevice s;
static struct pcidas64_private priv;

/* Draw a board among those with the subdevice under test (no filtering:
** the AO subdevice exists on only some models). */
static const struct pcidas64_board *setup (hegel_testcase *tc, bool want_ao)
{
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);
  int idx[ARRAY_SIZE (pcidas64_boards)];
  int n = 0;
  for (int i = 0; i < (int)ARRAY_SIZE (pcidas64_boards); i++) {
    const struct pcidas64_board *bd = &pcidas64_boards[i];
    if (want_ao ? (bd->ao_nchan > 0 && ao_cmd_is_supported (bd) && bd->ao_range_table)
                : (bd->ai_se_chans > 0 && bd->ai_range_table != NULL))
      idx[n++] = i;
  }
  if (n == 0) {
    hegel_health_fail ("no pcidas64 board has the subdevice under test");
    return NULL;
  }
  int b = idx[hegel_draw_int (tc, 0, n - 1)];
  const struct pcidas64_board *board = &pcidas64_boards[b];
  dev.board_ptr = board;
  dev.private = &priv;
  s.device = &dev;
  hegel_note (tc, board->name ? board->name : "(unnamed board)");
  return board;
}

static void test_ai (hegel_testcase *tc)
{
  const struct pcidas64_board *board = setup (tc, false);
  s.n_chan = board->ai_se_chans;
  s.len_chanlist = 0x2000;
  s.range_table = board->ai_range_table;
  s.subdev_flags = SDF_READABLE | SDF_GROUND | SDF_CMD_READ;
  struct h10c_chan_space cs = { (unsigned int)s.n_chan, (unsigned int)s.range_table->length,
                                64 };
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, ai_l, ai_n);
  h10c_note_cmd (tc, "input", &cmd);

  struct comedi_cmd one = cmd;
  int r1 = ai_cmdtest (&dev, &s, &one);
  if (r1 == 0 || r1 >= 4) {
    h10c_note_cmd (tc, "after step 4", &one);
    if (one.convert_src == TRIG_TIMER && board->layout != LAYOUT_4020) {
      HEGEL_ASSERT (one.convert_arg % TIMER_BASE == 0, "convert_arg %u not a multiple of 25",
                    one.convert_arg);
      HEGEL_ASSERT ((uint64_t)one.convert_arg <= (uint64_t)(max_counter_value + 3) * TIMER_BASE,
                    "convert_arg %u beyond the 24-bit counter", one.convert_arg);
      HEGEL_ASSERT (one.convert_arg >= 3 * TIMER_BASE, "convert_arg %u below 3 x 25",
                    one.convert_arg);
    }
    if (one.scan_begin_src == TRIG_TIMER) {
      HEGEL_ASSERT (one.scan_begin_arg % TIMER_BASE == 0,
                    "scan_begin_arg %u not a multiple of 25", one.scan_begin_arg);
      if (one.convert_src == TRIG_TIMER && board->layout != LAYOUT_4020)
        HEGEL_ASSERT ((uint64_t)one.scan_begin_arg
                      >= (uint64_t)one.chanlist_len * one.convert_arg,
                      "scan period %u shorter than %u conversions of %u ns (= %llu)",
                      one.scan_begin_arg, one.chanlist_len, one.convert_arg,
                      (unsigned long long)one.chanlist_len * one.convert_arg);
    }
  }
  h10c_check_convergence (tc, ai_cmdtest, &dev, &s, &cmd);
}

static void test_ao (hegel_testcase *tc)
{
  const struct pcidas64_board *board = setup (tc, true);
  s.n_chan = board->ao_nchan;
  s.len_chanlist = board->ao_nchan;
  s.range_table = board->ao_range_table;
  s.subdev_flags = SDF_READABLE | SDF_WRITABLE | SDF_GROUND | SDF_CMD_WRITE;
  struct h10c_chan_space cs = { (unsigned int)s.n_chan, (unsigned int)s.range_table->length,
                                (unsigned int)s.n_chan };
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, ao_l, ao_n);
  cmd.flags |= CMDF_WRITE;
  h10c_note_cmd (tc, "input", &cmd);
  int r = h10c_check_convergence (tc, ao_cmdtest, &dev, &s, &cmd);
  if (r == 0 && cmd.scan_begin_src == TRIG_TIMER) {
    HEGEL_ASSERT (cmd.scan_begin_arg % TIMER_BASE == 0, "AO scan %u not a multiple of 25",
                  cmd.scan_begin_arg);
    unsigned int d = cmd.scan_begin_arg / TIMER_BASE;
    HEGEL_ASSERT (d >= 2 && d - 2 <= (unsigned int)max_counter_value,
                  "AO scan %u: divisor %u - 2 does not fit the counter", cmd.scan_begin_arg, d);
  }
}

int main (void)
{
  hegel_run_test_n (test_ai, 2000);
  hegel_run_test_n (test_ao, 1000);
  return 0;
}
