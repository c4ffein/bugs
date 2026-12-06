/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* at73c213 happy path, as a contract:
**   - probe without platform data, without a DAC clock, or with an
**     ERR_PTR DAC clock fails with -ENXIO / that error and takes nothing;
**   - otherwise probe succeeds (exact DAC clock, SSC clock 20..200 MHz)
**     and leaves: the DAC clock enabled once, the SSC clock not enabled,
**     the irq and SSC held, one registered card with all controls, the
**     transmitter on, and the DAC registers (as the DAC holds them, and
**     equal to the driver's image) in the documented post-init state:
**     DAC on, outputs muted, PA precharge stopped, master power on;
**   - any number of suspend / resume pairs (no stream open) keeps those
**     counts, and never disables a clock that is off;
**   - remove turns the DAC and master power off, the transmitter off, and
**     releases everything. */
#include "at73_harness.h"

static void test_probe_remove (hegel_testcase *tc)
{
  struct spi_device *spi = hegel_alloc (tc, sizeof *spi);
  struct at73c213_board_info *board = hegel_alloc (tc, sizeof *board);
  struct snd_card *card;
  struct snd_at73c213 *chip;
  u8 expect[AT73_NREGS];
  int variant, r, i, cycles;
  char buf[160];

  at73_world_reset ();
  at73_probe_setup (tc, spi, board);

  variant = hegel_draw_int (tc, 0, 5);
  if (variant == 1) {
    spi->dev.platform_data = NULL;
  } else if (variant == 2) {
    board->dac_clk = NULL;
  } else if (variant == 3) {
    board->dac_clk = ERR_PTR (-EBUSY);
  }
  if (variant >= 1 && variant <= 3) {
    r = snd_at73c213_probe (spi);
    HEGEL_ASSERT (r == (variant == 3 ? -EBUSY : -ENXIO), "variant %d: probe returned %d",
                  variant, r);
    HEGEL_ASSERT (at73w.cards_live == 0 && at73w.ssc_held == 0 && at73w.irq_requested == 0,
                  "variant %d: probe failed but holds resources", variant);
    return;
  }

  r = snd_at73c213_probe (spi);
  snprintf (buf, sizeof buf, "ssc rate %lu, shortname '%s': probe %d", at73w.ssc_clk.rate,
            board->shortname, r);
  hegel_note (tc, buf);
  HEGEL_ASSERT (r == 0, "probe failed: %d", r);
  card = dev_get_drvdata (&spi->dev);
  HEGEL_ASSERT (card != NULL, "probe did not set drvdata");
  chip = card->private_data;

  HEGEL_ASSERT (at73w.dac_clk.enable_count == 1, "DAC clock enables %d after probe",
                at73w.dac_clk.enable_count);
  HEGEL_ASSERT (at73w.ssc_clk.enable_count == 0, "SSC clock enables %d after probe",
                at73w.ssc_clk.enable_count);
  HEGEL_ASSERT (at73w.irq_requested && at73w.ssc_held == 1, "irq %d / ssc %d after probe",
                at73w.irq_requested, at73w.ssc_held);
  HEGEL_ASSERT (card->registered && card->n_controls == AT73_NCTL && at73w.pcms_live == 1,
                "card registered %d, %d controls, %d pcms", card->registered, card->n_controls,
                at73w.pcms_live);
  HEGEL_ASSERT (strcmp (card->shortname, board->shortname) == 0, "shortname '%s' vs '%s'",
                card->shortname, board->shortname);
  HEGEL_ASSERT (at73w.tx_enabled, "transmitter not enabled after probe");
  HEGEL_ASSERT (chip->irq == at73w.ssc_irq, "chip irq %d", chip->irq);

  at73_post_init_image (expect);
  at73_note_image (tc, "DAC after probe", at73w.dac_regs);
  for (i = 0; i < AT73_NREGS; i++) {
    HEGEL_ASSERT (chip->reg_image[i] == at73w.dac_regs[i],
                  "reg %#x: image %#x, DAC %#x", i, chip->reg_image[i], at73w.dac_regs[i]);
    HEGEL_ASSERT (at73w.dac_regs[i] == expect[i], "reg %#x: DAC %#x, expected %#x after init",
                  i, at73w.dac_regs[i], expect[i]);
  }

  cycles = hegel_draw_int (tc, 0, 3);
  for (i = 0; i < cycles; i++) {
    r = snd_at73c213_suspend (&spi->dev);
    HEGEL_ASSERT (r == 0 && !at73w.tx_enabled, "suspend %d: ret %d, tx %d", i, r,
                  at73w.tx_enabled);
    r = snd_at73c213_resume (&spi->dev);
    HEGEL_ASSERT (r == 0 && at73w.tx_enabled, "resume %d: ret %d, tx %d", i, r, at73w.tx_enabled);
  }
  /* suspend / resume with no stream open must give back the counts probe
  ** left (SSC clock off, DAC clock on once), and suspend must never disable
  ** a clock that is off (the clk core WARNs "already disabled") */
  HEGEL_ASSERT (at73w.clk_underflow == 0,
                "suspend with no stream open disabled a clock that was off (%d times)",
                at73w.clk_underflow);
  HEGEL_ASSERT (at73w.ssc_clk.enable_count == 0, "SSC clock enables %d after %d PM cycles",
                at73w.ssc_clk.enable_count, cycles);
  HEGEL_ASSERT (at73w.dac_clk.enable_count == 1, "DAC clock enables %d after %d PM cycles",
                at73w.dac_clk.enable_count, cycles);

  snd_at73c213_remove (spi);
  HEGEL_ASSERT (at73w.dac_regs[DAC_CTRL] == 0 && at73w.dac_regs[DAC_PRECH] == 0,
                "remove left DAC_CTRL %#x, PRECH %#x", at73w.dac_regs[DAC_CTRL],
                at73w.dac_regs[DAC_PRECH]);
  HEGEL_ASSERT (!at73w.tx_enabled, "remove left the transmitter on");
  HEGEL_ASSERT (at73w.dac_clk.enable_count == 0, "DAC clock enables %d after remove",
                at73w.dac_clk.enable_count);
  HEGEL_ASSERT (at73w.ssc_clk.enable_count == 0, "SSC clock enables %d after remove",
                at73w.ssc_clk.enable_count);
  HEGEL_ASSERT (at73w.irq_requested == 0 && at73w.irq_bad_free == 0, "irq after remove");
  HEGEL_ASSERT (at73w.ssc_held == 0 && at73w.cards_live == 0 && at73w.ctl_live == 0
                && at73w.pcms_live == 0 && at73w.devs_live == 0,
                "resources after remove: ssc %d cards %d ctls %d pcms %d devs %d",
                at73w.ssc_held, at73w.cards_live, at73w.ctl_live, at73w.pcms_live,
                at73w.devs_live);
}

int main (void)
{
  hegel_run_test_n (test_probe_remove, 500);
  return 0;
}
