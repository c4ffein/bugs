/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* amplc_pci230.c: pci230_ns_to_single_timer / pci230_choose_clk_count.
**
** Property (differential against a 64-bit brute force): for every period
** ns the cmdtests admit (3200 .. 4294967295, see MAX_SPEED_AI_SE and
** MIN_SPEED_AI / MIN_SPEED_AO) and every rounding mode,
**   - the chosen clock is the fastest of 10 MHz .. 1 kHz whose rounded
**     count fits the 16-bit counter (count <= 65536), else 1 kHz;
**   - count is rounded as the flag says (ROUND_DOWN floor, ROUND_UP ceil,
**     NEAREST / anything else: half up);
**   - the period written back, *ns = count * timebase, is that exact
**     product: it must not wrap in 32 bits.  ROUND_UP must never return
**     a period shorter than asked, ROUND_DOWN never a longer one.
** The comedi core hands both values to userspace as "the period you get";
** a wrapped product reports a period unrelated to the programmed one. */
#include "hegel_c.h"
#include "drivers/comedi/drivers/amplc_pci230.c"
#include "comedi_stubs.h"

static const uint64_t ref_tb[6] = { 0, 100, 1000, 10000, 100000, 1000000 };

static uint64_t ref_round (uint64_t ns, uint64_t tb, unsigned int flags)
{
  switch (flags & CMDF_ROUND_MASK) {
  case CMDF_ROUND_DOWN: return ns / tb;
  case CMDF_ROUND_UP: return (ns + tb - 1) / tb;
  default: return (ns + tb / 2) / tb;     /* NEAREST and ROUND_UP_NEXT */
  }
}

static void test_ns_timer (hegel_testcase *tc)
{
  unsigned int ns;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0: ns = (unsigned int)hegel_draw_u64 (tc, 3200, 10000000); break;
  case 1: ns = UINT_MAX - (unsigned int)hegel_draw_u64 (tc, 0, 2000000); break;
  default: ns = (unsigned int)hegel_draw_u64 (tc, 3200, UINT_MAX); break;
  }
  unsigned int flags = (unsigned int)hegel_draw_int (tc, 0, 3) << 16;

  /* reference */
  unsigned int ref_clk;
  uint64_t ref_cnt = 0;
  for (ref_clk = 1; ref_clk <= 5; ref_clk++) {
    ref_cnt = ref_round (ns, ref_tb[ref_clk], flags);
    if (ref_cnt <= 65536 || ref_clk == 5)
      break;
  }
  uint64_t ref_period = ref_cnt * ref_tb[ref_clk];

  char msg[160];
  snprintf (msg, sizeof msg, "ns=%u flags=0x%x ref: clk=%u count=%llu period=%llu", ns, flags,
            ref_clk, (unsigned long long)ref_cnt, (unsigned long long)ref_period);
  hegel_note (tc, msg);

  unsigned int count = 0;
  unsigned int clk = pci230_choose_clk_count (ns, &count, flags);
  HEGEL_ASSERT (clk == ref_clk && count == ref_cnt,
                "choose_clk_count: clk=%u count=%u, expected clk=%u count=%llu",
                clk, count, ref_clk, (unsigned long long)ref_cnt);
  HEGEL_ASSERT (count <= 65536, "count %u does not fit the 16-bit counter", count);

  unsigned int out = ns;
  pci230_ns_to_single_timer (&out, flags);
  HEGEL_ASSERT ((uint64_t)out == ref_period,
                "ns_to_single_timer(%u) = %u, but count %llu x %llu ns = %llu "
                "(32-bit wrap)", ns, out, (unsigned long long)ref_cnt,
                (unsigned long long)ref_tb[ref_clk], (unsigned long long)ref_period);
  if ((flags & CMDF_ROUND_MASK) == CMDF_ROUND_UP)
    HEGEL_ASSERT (out >= ns, "ROUND_UP gave %u < requested %u", out, ns);
  if ((flags & CMDF_ROUND_MASK) == CMDF_ROUND_DOWN)
    HEGEL_ASSERT (out <= ns, "ROUND_DOWN gave %u > requested %u", out, ns);
}

int main (void)
{
  hegel_run_test_n (test_ns_timer, 2000);
  return 0;
}
