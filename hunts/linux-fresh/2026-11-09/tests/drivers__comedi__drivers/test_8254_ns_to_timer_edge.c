/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_ns_to_timer (drivers/comedi/drivers/comedi_8254.c) at the top
** of the unsigned range and with the slow time bases comedi_8254.h defines.
**
** Same contract as test_8254_ns_to_timer.c — divisor in [2, 65536], period
** exactly divisor * osc, a request above 65536 * osc gives the maximum
** divisor in every rounding mode — for:
**  - requests in [UINT_MAX - 65536, UINT_MAX] with osc 1..65535 (a comedi
**    cmd's *_arg is a user-supplied unsigned int), and
**  - osc = I8254_OSC_BASE_10KHZ / _1KHZ (100000 / 1000000 ns), where
**    65536 * osc no longer fits in 32 bits.
** Suspected red: DIV_ROUND_CLOSEST / DIV_ROUND_UP compute *nanosec + osc/2
** (or + osc - 1) in unsigned int, which wraps for the top requests, giving
** divisor 2 instead of 65536; and *nanosec = divisor * osc wraps for the
** slow bases. */
#include "t8254_common.h"

static void test_8254_ns_to_timer_edge (hegel_testcase * tc)
{
  char buf[200];
  unsigned osc, req;
  unsigned flags = t8254_draw_flags (tc);
  if (hegel_draw_int (tc, 0, 1)) {
    osc = (unsigned) hegel_draw_int (tc, 1, 65535);
    req = (unsigned) hegel_draw_u64 (tc, (uint64_t) UINT32_MAX - 65536, UINT32_MAX);
  } else {
    osc = hegel_draw_int (tc, 0, 1) ? I8254_OSC_BASE_10KHZ : I8254_OSC_BASE_1KHZ;
    req = (unsigned) hegel_draw_u64 (tc, 0, UINT32_MAX);
  }
  struct comedi_8254 * t = t8254_bare (osc);
  unsigned ns = req;
  snprintf (buf, sizeof buf, "osc %u req %u round %s", osc, req, t8254_round_name (flags));
  hegel_note (tc, buf);

  comedi_8254_ns_to_timer (t, &ns, flags);

  unsigned d = t->next_div;
  snprintf (buf, sizeof buf, "-> divisor %u, %u ns", d, ns);
  hegel_note (tc, buf);
  HEGEL_ASSERT (d >= 2 && d <= I8254_MAX_COUNT, "divisor %u out of [2, 65536]", d);
  HEGEL_ASSERT ((uint64_t) ns == (uint64_t) d * osc,
                "period %u != divisor %u * osc %u = %llu (wrapped)", ns, d, osc,
                (unsigned long long) d * osc);
  if ((uint64_t) req > 65536ull * osc)
    HEGEL_ASSERT (d == I8254_MAX_COUNT, "req %u above 65536*osc %u: divisor %u (round %s)",
                  req, osc, d, t8254_round_name (flags));
  free (t);
}

int main (void)
{
  hegel_run_test_n (test_8254_ns_to_timer_edge, 1000);
  return 0;
}
