/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, INSN_CONFIG_SET_CLOCK_SRC / GET_CLOCK_SRC):
** for every variant (e, m, 660x), every counter, and every clock source
** the variant documents (selection | prescale | invert), with a period
** that fits the ns->ps conversion (<= 4294967 ns):
**   - SET succeeds, GET succeeds and returns exactly the clock word set;
**   - GET's period is the timebase's own period (scaled by the prescaler,
**     ps truncated to ns) for on-board timebases, and the period the user
**     gave for every other source;
**   - configuring a second counter of the same device does not change the
**     first counter's clock;
**   - every register access stays inside the device's chips. */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static unsigned int expected_period (unsigned int clk, unsigned int period_ns)
{
  u64 base = nf_builtin_period_ps (clk & NI_GPCT_CLOCK_SRC_SELECT_MASK);

  if (!base)
    return period_ns;
  return (unsigned int)((base * nf_prescale_factor (clk)) / 1000);
}

static void test_clock_roundtrip (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  unsigned int clk = nf_draw_clock (tc, v);
  unsigned int period = (unsigned int)hegel_draw_int (tc, 0, 4294967);
  unsigned int got_clk = 0, got_period = 0;
  char buf[160];
  int ret;

  snprintf (buf, sizeof buf, "set clock 0x%08x period %u ns", clk, period);
  hegel_note (tc, buf);

  ret = nf_set_clock (c, clk, period);
  HEGEL_ASSERT (ret == 0, "SET_CLOCK_SRC 0x%08x failed: %d", clk, ret);
  ret = nf_get_clock (c, &got_clk, &got_period);
  HEGEL_ASSERT (ret == 0, "GET_CLOCK_SRC failed after setting 0x%08x: %d", clk, ret);
  HEGEL_ASSERT (got_clk == clk, "clock source round trip: set 0x%08x, got 0x%08x", clk, got_clk);
  HEGEL_ASSERT (got_period == expected_period (clk, period),
                "clock period round trip: clock 0x%08x set %u ns, got %u ns, expected %u ns",
                clk, period, got_period, expected_period (clk, period));

  /* a second counter of the same device must not disturb the first */
  if (d->num_counters > 1) {
    unsigned int j = (unsigned int)hegel_draw_int (tc, 0, (int)d->num_counters - 1);
    struct ni_gpct *c2 = &d->counters[j];

    if (c2 != c) {
      unsigned int clk2 = nf_draw_clock (tc, v);
      unsigned int period2 = (unsigned int)hegel_draw_int (tc, 0, 4294967);

      snprintf (buf, sizeof buf, "then counter %u: clock 0x%08x period %u ns", j, clk2, period2);
      hegel_note (tc, buf);
      ret = nf_set_clock (c2, clk2, period2);
      HEGEL_ASSERT (ret == 0, "SET_CLOCK_SRC on second counter failed: %d", ret);
      ret = nf_get_clock (c, &got_clk, &got_period);
      HEGEL_ASSERT (ret == 0 && got_clk == clk && got_period == expected_period (clk, period),
                    "second counter changed first counter's clock: 0x%08x/%u -> 0x%08x/%u",
                    clk, expected_period (clk, period), got_clk, got_period);
    }
  }
  HEGEL_ASSERT (nf.bad_access == 0, "register access outside the device's chips");
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_clock_roundtrip, 1000);
  return 0;
}
