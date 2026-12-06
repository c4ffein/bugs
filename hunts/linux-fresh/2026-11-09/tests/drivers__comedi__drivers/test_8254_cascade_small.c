/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_cascade_ns_to_timer (drivers/comedi/drivers/comedi_8254.c)
** for short periods: 0 .. 8 time-base periods.
**
** The shortest pacer the cascade can make is osc * 2 * 2 (an 8254 counter
** in mode 2 needs a count >= 2; the function's own early-exit test requires
** d1 > 1 and d2 > 1).  Properties, whatever the request and rounding:
**  - next_div1 and next_div2 are in [2, 65536];
**  - the returned period is exactly osc * d1 * d2, so never 0;
**  - a request below 4 * osc gets the shortest period, 4 * osc.
** Suspected red: below 4 * osc the search loop does not run (or finds only
** d2 = 1) and the function returns divisors 0 and a 0 ns period (0 means
** 65536 to the counter: the longest period, not the shortest); for
** 2..3 periods it can return d2 = 1. */
#include "t8254_common.h"

static void test_8254_cascade_small (hegel_testcase * tc)
{
  char buf[200];
  unsigned osc = t8254_draw_osc (tc);
  unsigned flags = t8254_draw_flags (tc);
  unsigned req = (unsigned) hegel_draw_u64 (tc, 0, 8ull * osc);
  struct comedi_8254 * t = t8254_bare (osc);
  unsigned ns = req;
  snprintf (buf, sizeof buf, "osc %u req %u round %s", osc, req, t8254_round_name (flags));
  hegel_note (tc, buf);

  comedi_8254_cascade_ns_to_timer (t, &ns, flags);

  unsigned d1 = t->next_div1, d2 = t->next_div2;
  snprintf (buf, sizeof buf, "-> d1 %u d2 %u, %u ns", d1, d2, ns);
  hegel_note (tc, buf);
  HEGEL_ASSERT (d1 >= 2 && d1 <= I8254_MAX_COUNT && d2 >= 2 && d2 <= I8254_MAX_COUNT,
                "req %u (osc %u, round %s): divisors %u, %u out of [2, 65536]", req, osc,
                t8254_round_name (flags), d1, d2);
  HEGEL_ASSERT ((uint64_t) ns == (uint64_t) osc * d1 * d2 && ns != 0,
                "period %u != %u * %u * %u", ns, osc, d1, d2);
  if ((uint64_t) req < 4ull * osc)
    HEGEL_ASSERT (ns == 4 * osc, "req %u below the minimum: got %u, expected %u", req, ns,
                  4 * osc);
  free (t);
}

int main (void)
{
  hegel_run_test_n (test_8254_cascade_small, 500);
  return 0;
}
