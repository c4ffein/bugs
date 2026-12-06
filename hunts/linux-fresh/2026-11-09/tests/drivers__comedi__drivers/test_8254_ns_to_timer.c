/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_ns_to_timer (drivers/comedi/drivers/comedi_8254.c): one
** counter's divisor for a period, in the ordinary range of requests.
**
** For a time base osc in 1..65535 ns and a requested period
** req <= UINT_MAX - osc (the extreme top is test_8254_ns_to_timer_edge.c),
** properties (contract, computed in 64-bit):
**  - the divisor (next_div) is in [2, I8254_MAX_COUNT];
**  - the returned period is exactly divisor * osc;
**  - inside the reachable range [2 * osc, 65536 * osc]:
**      round down:    out <= req < out + osc
**      round up:      out - osc < req <= out
**      round nearest (and UP_NEXT, which the driver treats as nearest):
**                     |out - req| <= osc / 2
**  - below it the divisor is 2, above it I8254_MAX_COUNT, whatever the
**    rounding mode;
**  - the current divisors (divisor, divisor1/2) are not touched. */
#include "t8254_common.h"

static void test_8254_ns_to_timer (hegel_testcase * tc)
{
  char buf[200];
  unsigned osc = t8254_draw_osc (tc);
  unsigned flags = t8254_draw_flags (tc);
  unsigned req;
  int region = hegel_draw_int (tc, 0, 3);
  uint64_t lo = 2ull * osc, hi = 65536ull * osc;
  uint64_t top = (uint64_t) UINT32_MAX - osc;
  if (region == 0)
    req = (unsigned) hegel_draw_u64 (tc, 0, lo);
  else if (region == 1)
    req = (unsigned) hegel_draw_u64 (tc, lo, hi < top ? hi : top);
  else if (region == 2)
    req = (unsigned) hegel_draw_u64 (tc, hi < top ? hi : top, top);
  else
    req = (unsigned) hegel_draw_u64 (tc, 0, top);

  struct comedi_8254 * t = t8254_bare (osc);
  t->divisor = 7;
  t->divisor1 = 11;
  t->divisor2 = 13;
  unsigned ns = req;
  snprintf (buf, sizeof buf, "osc %u req %u round %s (flags 0x%x)", osc, req,
            t8254_round_name (flags), flags);
  hegel_note (tc, buf);

  comedi_8254_ns_to_timer (t, &ns, flags);

  unsigned d = t->next_div;
  snprintf (buf, sizeof buf, "-> divisor %u, %u ns", d, ns);
  hegel_note (tc, buf);
  HEGEL_ASSERT (d >= 2 && d <= I8254_MAX_COUNT, "divisor %u out of [2, 65536]", d);
  HEGEL_ASSERT ((uint64_t) ns == (uint64_t) d * osc, "period %u != divisor %u * osc %u", ns, d,
                osc);
  HEGEL_ASSERT (t->divisor == 7 && t->divisor1 == 11 && t->divisor2 == 13,
                "current divisors changed");

  uint64_t r = req, o = ns;
  if (r < lo) {
    HEGEL_ASSERT (d == 2, "req %u below 2*osc: divisor %u, expected 2", req, d);
  } else if (r > hi) {
    HEGEL_ASSERT (d == I8254_MAX_COUNT, "req %u above 65536*osc: divisor %u, expected 65536",
                  req, d);
  } else {
    switch (flags & CMDF_ROUND_MASK) {
    case CMDF_ROUND_DOWN:
      HEGEL_ASSERT (o <= r && r < o + osc, "round down: req %u -> %u", req, ns);
      break;
    case CMDF_ROUND_UP:
      HEGEL_ASSERT (o >= r && o - osc < r, "round up: req %u -> %u", req, ns);
      break;
    default:
      HEGEL_ASSERT ((o > r ? o - r : r - o) <= osc / 2, "round nearest: req %u -> %u (osc %u)",
                    req, ns, osc);
      break;
    }
  }
  free (t);
}

int main (void)
{
  hegel_run_test_n (test_8254_ns_to_timer, 2000);
  return 0;
}
