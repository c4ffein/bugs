/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_cascade_ns_to_timer (drivers/comedi/drivers/comedi_8254.c)
** for long periods: 5000 time-base periods up to UINT_MAX / 2 ns.
**
** With d = max(2, ceil((req / osc) / 65536)), the multiples of d near
** req / osc are achievable (cofactor <= 65536) and the search visits them,
** so the best achievable period on each side is within (d + 2) * osc of the
** request.  Properties:
**  - next_div1, next_div2 in [2, 65536]; period exactly osc * d1 * d2 (no
**    32-bit wrap);
**  - round down: out <= req and req - out < (d + 2) * osc;
**  - round up:   out >= req and out - req < (d + 2) * osc;
**  - nearest:    |out - req| < (d + 2) * osc;
**  - idempotence: asking again for the returned period returns it. */
#include "t8254_common.h"

static void test_8254_cascade_large (hegel_testcase * tc)
{
  char buf[200];
  unsigned osc = t8254_draw_osc (tc);
  unsigned flags = t8254_draw_flags (tc);
  uint64_t lo = 5000ull * osc, hi = UINT32_MAX / 2;
  hegel_assume (tc, lo <= hi);
  unsigned req = (unsigned) hegel_draw_u64 (tc, lo, hi);
  struct comedi_8254 * t = t8254_bare (osc);
  unsigned ns = req;
  snprintf (buf, sizeof buf, "osc %u req %u round %s", osc, req, t8254_round_name (flags));
  hegel_note (tc, buf);

  comedi_8254_cascade_ns_to_timer (t, &ns, flags);

  unsigned d1 = t->next_div1, d2 = t->next_div2;
  snprintf (buf, sizeof buf, "-> d1 %u d2 %u, %u ns", d1, d2, ns);
  hegel_note (tc, buf);
  HEGEL_ASSERT (d1 >= 2 && d1 <= I8254_MAX_COUNT && d2 >= 2 && d2 <= I8254_MAX_COUNT,
                "divisors %u, %u out of [2, 65536]", d1, d2);
  HEGEL_ASSERT ((uint64_t) ns == (uint64_t) osc * d1 * d2, "period %u != %u * %u * %u", ns,
                osc, d1, d2);

  uint64_t div = req / osc;
  uint64_t d = (div + 65535) / 65536;
  if (d < 2) d = 2;
  uint64_t tol = (d + 2) * osc, o = ns, r = req;
  switch (flags & CMDF_ROUND_MASK) {
  case CMDF_ROUND_DOWN:
    HEGEL_ASSERT (o <= r && r - o < tol, "round down: req %u -> %u (tolerance %llu)", req, ns,
                  (unsigned long long) tol);
    break;
  case CMDF_ROUND_UP:
    HEGEL_ASSERT (o >= r && o - r < tol, "round up: req %u -> %u (tolerance %llu)", req, ns,
                  (unsigned long long) tol);
    break;
  default:
    HEGEL_ASSERT ((o > r ? o - r : r - o) < tol, "nearest: req %u -> %u (tolerance %llu)", req,
                  ns, (unsigned long long) tol);
    break;
  }
  unsigned ns2 = ns;
  comedi_8254_cascade_ns_to_timer (t, &ns2, flags);
  HEGEL_ASSERT (ns2 == ns, "asking again for %u ns gave %u ns", ns, ns2);
  free (t);
}

int main (void)
{
  hegel_run_test_n (test_8254_cascade_large, 500);
  return 0;
}
