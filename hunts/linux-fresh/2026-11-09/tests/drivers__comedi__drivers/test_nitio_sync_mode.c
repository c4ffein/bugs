/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_set_sync_mode, reached through
** INSN_CONFIG_SET_CLOCK_SRC then INSN_CONFIG_SET_COUNTER_MODE on the m
** series and 660x): the "alternate synchronisation" bit of the counting
** mode register is set exactly when the comment in ni_tio_set_sync_mode
** says it should be:
**   - the counting mode is a quadrature mode or sync-source mode, or
**   - the clock period is known (non zero) and shorter than 25 ns,
** where the clock period is the timebase's period times its prescaler for
** on-board timebases, and the period the user supplied otherwise (any
** 32-bit ns value, computed here in 64 bits).
** Expected red for user periods above 4294967 ns, whose ps value wraps in
** ni_tio_set_clock_src (see test_nitio_clock_period.c). */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static void test_sync_mode (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 1, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  unsigned int clk = nf_draw_clock (tc, v);
  unsigned int period, cnt_mode, mode, bits, mask = nf_alt_sync_mask (v);
  u64 base, ps;
  bool force, want;
  char buf[192];
  int ret;

  if (hegel_draw_bool (tc))
    period = (unsigned int)hegel_draw_int (tc, 0, 100);
  else
    period = (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
  cnt_mode = (unsigned int)hegel_draw_int (tc, 0, 7);
  mode = (cnt_mode << NI_GPCT_COUNTING_MODE_SHIFT) |
         ((unsigned int)hegel_draw_int (tc, 0, 3) << NI_GPCT_COUNTING_DIRECTION_SHIFT);

  snprintf (buf, sizeof buf, "clock 0x%08x period %u ns, counter mode 0x%08x", clk, period, mode);
  hegel_note (tc, buf);

  ret = nf_set_clock (c, clk, period);
  HEGEL_ASSERT (ret == 0, "SET_CLOCK_SRC 0x%08x failed: %d", clk, ret);
  ret = nf_set_mode (c, mode);
  HEGEL_ASSERT (ret == 0, "SET_COUNTER_MODE 0x%08x failed: %d", mode, ret);

  base = nf_builtin_period_ps (clk & NI_GPCT_CLOCK_SRC_SELECT_MASK);
  ps = base ? base * nf_prescale_factor (clk) : (u64)period * 1000u;
  force = cnt_mode == 1 || cnt_mode == 2 || cnt_mode == 3 || cnt_mode == 6;
  want = force || (ps != 0 && ps < 25000);
  bits = nf_soft (c, NITIO_CNT_MODE_REG (c->counter_index)) & mask;
  HEGEL_ASSERT (bits == (want ? mask : 0u),
                "alt sync bit is %s, expected %s (clock period %llu ps, counting mode %u)",
                bits ? "set" : "clear", want ? "set" : "clear",
                (unsigned long long)ps, cnt_mode);
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_sync_mode, 1000);
  return 0;
}
