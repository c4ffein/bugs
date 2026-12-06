/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* snd_at73c213_set_bitrate when the DAC clock cannot be rounded:
** clk_round_rate() returning 0 (no rate possible; also what the clk core
** returns for a NULL clock) or a negative errno.  The driver must not
** report success then: "returns 0" means the SSC divider was written and
** chip->bitrate is a usable rate (pcm_open copies it into rate_min and
** rate_max).  Contract: r == 0 implies bitrate in [BITRATE_MIN,
** BITRATE_MAX] and the DAC clock was set. */
#include "at73_harness.h"

static void test_round_fail (hegel_testcase *tc)
{
  struct snd_at73c213 *chip;
  struct at73c213_board_info *board;
  struct spi_device *spi;
  unsigned long rate;
  int r;
  char buf[200];

  at73_world_reset ();
  chip = hegel_alloc (tc, sizeof *chip);
  board = hegel_alloc (tc, sizeof *board);
  spi = hegel_alloc (tc, sizeof *spi);

  rate = (unsigned long) hegel_draw_u64 (tc, 2000000UL, 400000000UL);
  at73w.ssc_clk.rate = rate;
  at73w.dac_clk.round_mode = hegel_draw_int (tc, AT73_ROUND_ZERO, AT73_ROUND_ERROR);
  chip->spi = spi;
  chip->board = board;
  board->dac_clk = &at73w.dac_clk;
  chip->ssc = ssc_request (0);

  r = snd_at73c213_set_bitrate (chip);
  snprintf (buf, sizeof buf, "ssc rate %lu, round mode %s: returned %d, bitrate %lu, CMR %u",
            rate, at73w.dac_clk.round_mode == AT73_ROUND_ZERO ? "zero" : "error", r,
            chip->bitrate, at73w.mmio[SSC_CMR / 4]);
  hegel_note (tc, buf);

  HEGEL_ASSERT (r <= 0, "returned %d", r);
  if (r == 0) {
    HEGEL_ASSERT (chip->bitrate >= BITRATE_MIN && chip->bitrate <= BITRATE_MAX,
                  "set_bitrate returned success with bitrate %lu", chip->bitrate);
    HEGEL_ASSERT (at73w.dac_clk.set_calls == 1, "success but the DAC clock was never set");
  }
}

int main (void)
{
  hegel_run_test_n (test_round_fail, 300);
  return 0;
}
