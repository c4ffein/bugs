/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* dt282x.c: dt282x_ns_to_timer, dt282x_ai_cmdtest, dt282x_ao_cmdtest.
**
** Properties:
**  1. ns_to_timer, differential against a brute force over the timer's
**     achievable periods (base 250 ns x prescale 2^p, p in {0,2..15}
**     — 1 is skipped, "0 and 1 are both divide by 1" — times a divider
**     1..255), for every period the cmdtests admit (5000 .. OSC_MAX):
**       - the returned TMRCTR value decodes (prescale = bits 8..11,
**         divider = 255 - bits 0..7) to exactly the period written back;
**       - ROUND_DOWN gives the longest achievable period <= ns,
**         ROUND_UP the shortest >= ns, NEAREST is within half a step
**         of the chosen prescale and no farther than the best of the
**         DOWN / UP candidates by more than that step;
**  2. both cmdtests converge (h10c_cmd.h) on every board. */
#include "hegel_c.h"
#include "drivers/comedi/drivers/dt282x.c"
#include "comedi_stubs.h"
#include "h10c_cmd.h"

static uint64_t best_down (uint64_t ns)
{
  uint64_t best = 0;
  for (int p = 0; p <= 15; p++) {
    if (p == 1) continue;
    uint64_t base = 250ull << p;
    uint64_t d = ns / base;
    if (d > 255) d = 255;
    if (d >= 1 && d * base <= ns && d * base > best)
      best = d * base;
  }
  return best;
}

static uint64_t best_up (uint64_t ns)
{
  uint64_t best = UINT64_MAX;
  for (int p = 0; p <= 15; p++) {
    if (p == 1) continue;
    uint64_t base = 250ull << p;
    uint64_t d = (ns + base - 1) / base;
    if (d < 1) d = 1;
    if (d <= 255 && d * base < best)
      best = d * base;
  }
  return best;
}

static void test_ns_to_timer (hegel_testcase *tc)
{
  unsigned int ns;
  if (hegel_draw_bool (tc))
    ns = (unsigned int)hegel_draw_u64 (tc, 5000, 300000);
  else
    ns = (unsigned int)hegel_draw_u64 (tc, 5000, DT2821_OSC_MAX);
  unsigned int flags = (unsigned int)hegel_draw_int (tc, 0, 3) << 16;
  unsigned int out = ns;
  unsigned int reg = dt282x_ns_to_timer (&out, flags);
  unsigned int p = (reg >> 8) & 0xf;
  unsigned int div = 255 - (reg & 0xff);
  char msg[128];
  snprintf (msg, sizeof msg, "ns=%u flags=0x%x -> %u (reg 0x%x: prescale %u divider %u)",
            ns, flags, out, reg, p, div);
  hegel_note (tc, msg);

  HEGEL_ASSERT (p != 1, "prescale 1 selected");
  HEGEL_ASSERT (div >= 1, "divider 0 for a period of %u ns", ns);
  HEGEL_ASSERT ((uint64_t)out == (uint64_t)div * (250ull * DT2821_PRESCALE (p)),
                "register decodes to %llu ns, but %u ns reported",
                (unsigned long long)div * (250ull * DT2821_PRESCALE (p)), out);
  uint64_t lo = best_down (ns), hi = best_up (ns);
  switch (flags & CMDF_ROUND_MASK) {
  case CMDF_ROUND_DOWN:
    HEGEL_ASSERT (out == lo, "ROUND_DOWN: %u, best achievable <= ns is %llu", out,
                  (unsigned long long)lo);
    break;
  case CMDF_ROUND_UP:
    HEGEL_ASSERT (out == hi, "ROUND_UP: %u, best achievable >= ns is %llu", out,
                  (unsigned long long)hi);
    break;
  default: {
    uint64_t step = 250ull * DT2821_PRESCALE (p);
    uint64_t err = out > ns ? out - ns : ns - out;
    uint64_t best = (ns - lo) < (hi - ns) ? ns - lo : hi - ns;
    HEGEL_ASSERT (2 * err <= step, "NEAREST: %u is %llu ns off with a %llu ns step", out,
                  (unsigned long long)err, (unsigned long long)step);
    HEGEL_ASSERT (err <= best + step, "NEAREST: %u is %llu ns off, best is %llu", out,
                  (unsigned long long)err, (unsigned long long)best);
  }
  }
}

static const unsigned int ai_start[] = { TRIG_NOW };
static const unsigned int ai_scan[] = { TRIG_FOLLOW, TRIG_EXT };
static const unsigned int ai_conv[] = { TRIG_TIMER };
static const unsigned int ai_end[] = { TRIG_COUNT };
static const unsigned int ai_stop[] = { TRIG_COUNT, TRIG_NONE };
static const unsigned int *const ai_l[5] = { ai_start, ai_scan, ai_conv, ai_end, ai_stop };
static const int ai_n[5] = { 1, 2, 1, 1, 2 };
static const unsigned int ao_start[] = { TRIG_INT };
static const unsigned int ao_scan[] = { TRIG_TIMER };
static const unsigned int ao_conv[] = { TRIG_NOW };
static const unsigned int *const ao_l[5] = { ao_start, ao_scan, ao_conv, ai_end, ai_stop };
static const int ao_n[5] = { 1, 1, 1, 1, 2 };

static void test_cmdtests (hegel_testcase *tc)
{
  static struct comedi_device dev;
  static struct comedi_subdevice s;
  static struct dt282x_private priv;
  memset (&dev, 0, sizeof dev);
  memset (&s, 0, sizeof s);
  memset (&priv, 0, sizeof priv);
  int b = hegel_draw_int (tc, 0, (int)ARRAY_SIZE (boardtypes) - 1);
  const struct dt282x_board *board = &boardtypes[b];
  dev.board_ptr = board;
  dev.private = &priv;
  s.device = &dev;
  bool ao = board->dachan && hegel_draw_bool (tc);
  hegel_note (tc, board->name);
  hegel_note (tc, ao ? "AO" : "AI");
  if (ao) {
    s.n_chan = board->dachan;
    s.range_table = &dt282x_ao_range;
    s.subdev_flags = SDF_WRITABLE | SDF_CMD_WRITE;
  } else {
    s.n_chan = board->adchan_se ? board->adchan_se : board->adchan_di;
    s.range_table = opt_ai_range_lkup (board->ispgl, 0);
    s.subdev_flags = SDF_READABLE | SDF_CMD_READ;
  }
  s.len_chanlist = s.n_chan;
  struct h10c_chan_space cs = { (unsigned int)s.n_chan, (unsigned int)s.range_table->length,
                                (unsigned int)s.n_chan };
  struct comedi_cmd cmd;
  h10c_draw_cmd (tc, &cmd, &cs, ao ? ao_l : ai_l, ao ? ao_n : ai_n);
  if (ao)
    cmd.flags |= CMDF_WRITE;
  h10c_note_cmd (tc, "input", &cmd);
  h10c_check_convergence (tc, ao ? dt282x_ao_cmdtest : dt282x_ai_cmdtest, &dev, &s, &cmd);
}

int main (void)
{
  hegel_run_test_n (test_ns_to_timer, 2000);
  hegel_run_test_n (test_cmdtests, 1000);
  return 0;
}
