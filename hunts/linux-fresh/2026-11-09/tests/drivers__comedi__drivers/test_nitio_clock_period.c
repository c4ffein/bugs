/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_set_clock_src / ni_tio_get_clock_src):
** for a clock source whose period the user supplies (PFI, RTSI, source
** pins, next gate / next TC, ...), INSN_CONFIG_SET_CLOCK_SRC with ANY
** 32-bit period in ns (data[2] is an unsigned int from userspace), followed
** by INSN_CONFIG_GET_CLOCK_SRC, returns the same period.
**
** Reading ni_tio_set_clock_src: `counter->clock_period_ps = period_ns * 1000;`
** multiplies in unsigned int before widening to u64, so periods above
** 4294967 ns (~4.3 ms, a 232 Hz external clock) wrap.  This test is
** expected red there. */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static void test_clock_period (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  unsigned int list[48], user[48];
  unsigned int n = nf_clock_list (v, list), nu = 0, i, clk, period;
  unsigned int got_clk = 0, got_period = 0;
  char buf[160];
  int ret;

  for (i = 0; i < n; i++)
    if (!nf_builtin_period_ps (list[i]))
      user[nu++] = list[i];
  clk = user[hegel_draw_int (tc, 0, (int)nu - 1)];
  if (v != ni_gpct_variant_e_series && hegel_draw_bool (tc))
    clk |= NI_GPCT_PRESCALE_X2_CLOCK_SRC_BITS;
  period = (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);

  snprintf (buf, sizeof buf, "set clock 0x%08x period %u ns", clk, period);
  hegel_note (tc, buf);
  ret = nf_set_clock (c, clk, period);
  HEGEL_ASSERT (ret == 0, "SET_CLOCK_SRC 0x%08x failed: %d", clk, ret);
  ret = nf_get_clock (c, &got_clk, &got_period);
  HEGEL_ASSERT (ret == 0, "GET_CLOCK_SRC failed: %d", ret);
  HEGEL_ASSERT (got_period == period,
                "user clock period lost: set %u ns, GET_CLOCK_SRC reports %u ns "
                "(clock_period_ps = %llu)",
                period, got_period, (unsigned long long)c->clock_period_ps);
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_clock_period, 1000);
  return 0;
}
