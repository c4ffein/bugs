/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* at73c213 probe / remove error paths.  One drawn integer picks which
** failable call fails (card alloc, ssc_request, a clock enable or set_rate,
** request_irq, any SPI write, pcm / device / control creation, card
** registration — or one of remove's own calls, or nothing).  Then probe;
** if it succeeded, remove.  Afterwards the world must be back where it
** started:
**   - both clocks at their initial enable count (0), never disabled more
**     than enabled;
**   - the irq released (and never freed while not held), the SSC released
**     once;
**   - no card, device, pcm or control alive.
** Each resource is its own assert, so distinct leaks shrink separately. */
#include "at73_harness.h"

static void test_probe_cleanup (hegel_testcase *tc)
{
  struct spi_device *spi = hegel_alloc (tc, sizeof *spi);
  struct at73c213_board_info *board = hegel_alloc (tc, sizeof *board);
  int fail_at, r;
  char buf[200];

  at73_world_reset ();
  at73_probe_setup (tc, spi, board);
  fail_at = hegel_draw_int (tc, 0, 90);
  at73w.fail_at = fail_at;

  r = snd_at73c213_probe (spi);
  snprintf (buf, sizeof buf, "fail_at %d: probe returned %d after %d failable calls; failed: %s",
            fail_at, r, at73w.ops, at73w.failed_what ? at73w.failed_what : "nothing");
  hegel_note (tc, buf);
  if (r == 0) {
    HEGEL_ASSERT (at73w.failed_op == 0, "probe succeeded although %s failed", at73w.failed_what);
    snd_at73c213_remove (spi);
    snprintf (buf, sizeof buf, "removed; failed: %s (op %d of %d)",
              at73w.failed_what ? at73w.failed_what : "nothing", at73w.failed_op, at73w.ops);
    hegel_note (tc, buf);
  } else {
    HEGEL_ASSERT (r < 0, "probe returned %d", r);
    HEGEL_ASSERT (at73w.failed_op != 0, "probe failed (%d) with nothing failing", r);
  }

  HEGEL_ASSERT (at73w.dac_clk.enable_count == 0,
                "DAC clock left enabled (%d) after %s (%s failed)",
                at73w.dac_clk.enable_count, r == 0 ? "probe + remove" : "failed probe",
                at73w.failed_what ? at73w.failed_what : "nothing");
  HEGEL_ASSERT (at73w.ssc_clk.enable_count == 0, "SSC clock left enabled (%d) (%s failed)",
                at73w.ssc_clk.enable_count, at73w.failed_what ? at73w.failed_what : "nothing");
  HEGEL_ASSERT (at73w.clk_underflow == 0, "a clock was disabled more than enabled (%d)",
                at73w.clk_underflow);
  HEGEL_ASSERT (at73w.irq_requested == 0, "irq still requested (%s failed)",
                at73w.failed_what ? at73w.failed_what : "nothing");
  HEGEL_ASSERT (at73w.irq_bad_free == 0, "free_irq on an irq not held (%d)", at73w.irq_bad_free);
  HEGEL_ASSERT (at73w.ssc_held == 0, "SSC still held (%s failed)",
                at73w.failed_what ? at73w.failed_what : "nothing");
  HEGEL_ASSERT (at73w.ssc_bad_free == 0, "SSC freed twice");
  HEGEL_ASSERT (at73w.cards_live == 0, "card leaked");
  HEGEL_ASSERT (at73w.devs_live == 0 && at73w.dev_bad_free == 0, "snd_device leaked (%d) or bad free (%d)",
                at73w.devs_live, at73w.dev_bad_free);
  HEGEL_ASSERT (at73w.pcms_live == 0, "pcm leaked");
  HEGEL_ASSERT (at73w.ctl_live == 0 && at73w.ctl_bad_remove == 0,
                "controls leaked (%d) or bad remove (%d)", at73w.ctl_live, at73w.ctl_bad_remove);
  HEGEL_ASSERT (at73w.mmio_bad == 0, "MMIO outside the SSC window");
}

int main (void)
{
  hegel_run_test_n (test_probe_cleanup, 1500);
  return 0;
}
