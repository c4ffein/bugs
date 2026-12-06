/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* snd_at73c213_set_bitrate contract, for SSC clocks the hardware runs on
** (the peripheral bus clock, 2..400 MHz here) and three kinds of DAC clock
** (exact, parent / n, rounded down to a step):
**   - it returns 0 or a negative errno;
**   - on 0: the bitrate lies within the driver's own hardware limits
**     [BITRATE_MIN, BITRATE_MAX] = [8000, 50000];
**     the SSC divider written to CMR fits its 12-bit DIV field, is >= 1,
**     and the bitrate is ssc_rate / (CMR * 2 * 32) (stereo, 16-bit);
**     the DAC clock was set once, to 256 x bitrate (to the 256 Hz the
**     driver tolerates: dac_rate / 256 == bitrate);
**   - with an exact DAC clock it must succeed.
** test_bitrate_target8k.c reruns this with the Kconfig target at its
** minimum, 8000.  AT73_SSC_MIN / AT73_SSC_MAX can be overridden. */
#include "at73_harness.h"

#ifndef AT73_SSC_MIN
#define AT73_SSC_MIN 2000000UL
#endif
#ifndef AT73_SSC_MAX
#define AT73_SSC_MAX 400000000UL
#endif

static void test_bitrate (hegel_testcase *tc)
{
  struct snd_at73c213 *chip;
  struct at73c213_board_info *board;
  struct spi_device *spi;
  unsigned long rate;
  int mode, r;
  char buf[200];

  at73_world_reset ();
  chip = hegel_alloc (tc, sizeof *chip);
  board = hegel_alloc (tc, sizeof *board);
  spi = hegel_alloc (tc, sizeof *spi);

  rate = (unsigned long) hegel_draw_u64 (tc, AT73_SSC_MIN, AT73_SSC_MAX);
  at73w.ssc_clk.rate = rate;
  mode = hegel_draw_int (tc, AT73_ROUND_EXACT, AT73_ROUND_STEP);
  at73w.dac_clk.round_mode = mode;
  if (mode == AT73_ROUND_DIVIDER)
    at73w.dac_clk.parent = (unsigned long) hegel_draw_u64 (tc, 1000000UL, 400000000UL);
  if (mode == AT73_ROUND_STEP)
    at73w.dac_clk.step = (unsigned long) hegel_draw_u64 (tc, 1, 2000000UL);

  chip->spi = spi;
  chip->board = board;
  board->dac_clk = &at73w.dac_clk;
  chip->ssc = ssc_request (0);
  HEGEL_ASSERT (!IS_ERR (chip->ssc), "fake ssc_request failed");

  snprintf (buf, sizeof buf, "target %d, ssc rate %lu, dac clock mode %d (parent %lu, step %lu)",
            CONFIG_SND_AT73C213_TARGET_BITRATE, rate, mode, at73w.dac_clk.parent,
            at73w.dac_clk.step);
  hegel_note (tc, buf);

  r = snd_at73c213_set_bitrate (chip);
  {
    unsigned long cmr = at73w.mmio[SSC_CMR / 4];
    snprintf (buf, sizeof buf, "returned %d, bitrate %lu, CMR %lu, dac rate %lu (set %d times)",
              r, chip->bitrate, cmr, at73w.dac_clk.rate, at73w.dac_clk.set_calls);
    hegel_note (tc, buf);

    HEGEL_ASSERT (r <= 0, "set_bitrate returned %d", r);
#if AT73_SSC_MIN >= 2000000UL
    if (mode == AT73_ROUND_EXACT)
      HEGEL_ASSERT (r == 0, "exact DAC clock, ssc rate %lu: set_bitrate failed (%d)", rate, r);
#endif
    if (r != 0)
      return;
    HEGEL_ASSERT (chip->bitrate >= BITRATE_MIN, "bitrate %lu below BITRATE_MIN", chip->bitrate);
    HEGEL_ASSERT (chip->bitrate <= BITRATE_MAX,
                  "bitrate %lu above BITRATE_MAX (hardware limit) for ssc rate %lu",
                  chip->bitrate, rate);
    HEGEL_ASSERT (cmr >= 1 && cmr <= 4095, "CMR divider %lu outside the 12-bit DIV field", cmr);
    HEGEL_ASSERT (chip->bitrate == rate / (cmr * 2 * 32),
                  "bitrate %lu but the SSC clocks %lu (CMR %lu)", chip->bitrate,
                  rate / (cmr * 2 * 32), cmr);
    HEGEL_ASSERT (at73w.dac_clk.set_calls == 1, "DAC clock set %d times", at73w.dac_clk.set_calls);
    HEGEL_ASSERT (at73w.dac_clk.rate / 256 == chip->bitrate,
                  "DAC clock %lu is not 256 x bitrate %lu", at73w.dac_clk.rate, chip->bitrate);
  }
}

int main (void)
{
  hegel_run_test_n (test_bitrate, 2000);
  return 0;
}
