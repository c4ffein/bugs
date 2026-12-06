/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_set_clock_src through
** INSN_CONFIG_SET_CLOCK_SRC, m series and 660x): a clock word the variant
** does not support -- an unknown selection, or the undefined prescale
** value 0x30000000 (NI_GPCT_PRESCALE_MODE_CLOCK_SRC_MASK with both bits) --
** is rejected with -EINVAL AND leaves the configured clock (as reported by
** GET_CLOCK_SRC) unchanged.
**
** Reading ni_tio_set_clock_src: an unknown selection is rejected before
** any write (expected green), but the prescale value is validated only
** after the input-select register (source select + polarity) was already
** rewritten, so the bad-prescale case is expected red. */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static void test_clock_reject (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 1, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  unsigned int list[48];
  unsigned int n = nf_clock_list (v, list);
  unsigned int good = nf_draw_clock (tc, v);
  unsigned int period = (unsigned int)hegel_draw_int (tc, 1, 1000000);
  unsigned int bad, clk0 = 0, per0 = 0, clk1 = 0, per1 = 0;
  bool bad_prescale = hegel_draw_bool (tc);
  char buf[160];
  int ret;

  if (bad_prescale) {
    bad = list[hegel_draw_int (tc, 0, (int)n - 1)] | NI_GPCT_PRESCALE_MODE_CLOCK_SRC_MASK;
  } else {
    bad = (unsigned int)hegel_draw_int (tc, 0, NI_GPCT_CLOCK_SRC_SELECT_MASK);
    hegel_assume (tc, !nf_in_list (list, n, bad));
  }
  if (hegel_draw_bool (tc))
    bad |= NI_GPCT_INVERT_CLOCK_SRC_BIT;

  snprintf (buf, sizeof buf, "good clock 0x%08x (%u ns) then unsupported 0x%08x", good, period, bad);
  hegel_note (tc, buf);

  ret = nf_set_clock (c, good, period);
  HEGEL_ASSERT (ret == 0, "SET_CLOCK_SRC 0x%08x failed: %d", good, ret);
  ret = nf_get_clock (c, &clk0, &per0);
  HEGEL_ASSERT (ret == 0, "GET_CLOCK_SRC failed: %d", ret);

  ret = nf_set_clock (c, bad, period + 1);
  HEGEL_ASSERT (ret == -EINVAL, "unsupported clock word 0x%08x accepted (ret %d)", bad, ret);
  ret = nf_get_clock (c, &clk1, &per1);
  HEGEL_ASSERT (ret == 0, "GET_CLOCK_SRC failed after a rejected set: %d", ret);
  HEGEL_ASSERT (clk1 == clk0 && per1 == per0,
                "rejected SET_CLOCK_SRC 0x%08x changed the clock: 0x%08x/%u ns -> 0x%08x/%u ns",
                bad, clk0, per0, clk1, per1);
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_clock_reject, 1000);
  return 0;
}
