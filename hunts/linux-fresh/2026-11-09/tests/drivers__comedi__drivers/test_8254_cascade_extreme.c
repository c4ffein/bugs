/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_cascade_ns_to_timer (drivers/comedi/drivers/comedi_8254.c)
** for the longest requests: UINT_MAX / 2 .. UINT_MAX ns (a comedi cmd's
** scan_begin_arg / convert_arg is a user-supplied unsigned int and the
** drivers' cmdtest pass it here without an upper bound).
**
** Properties, for the time bases drivers use:
**  - next_div1, next_div2 in [2, 65536] and the period exactly
**    osc * d1 * d2 (no 32-bit wrap), so never 0;
**  - round down: out <= req;
**  - round up / nearest: out > 0 and, when some achievable period lies in
**    [req, UINT_MAX], round up gives out >= req.
** Suspected red: osc * d1 * d2 is computed in unsigned int inside the
** search; near UINT_MAX the products wrap, no upper bound is found, and
** round up / nearest return d1 = d2 = 0 and 0 ns. */
#include "t8254_common.h"

static void test_8254_cascade_extreme (hegel_testcase * tc)
{
  char buf[200];
  static const unsigned common[] = { 50, 100, 125, 200, 250, 500, 1000, 10000 };
  unsigned osc = common[hegel_draw_int (tc, 0, 7)];
  unsigned flags = t8254_draw_flags (tc);
  unsigned req = (unsigned) hegel_draw_u64 (tc, UINT32_MAX / 2, UINT32_MAX);
  struct comedi_8254 * t = t8254_bare (osc);
  unsigned ns = req;
  snprintf (buf, sizeof buf, "osc %u req %u round %s", osc, req, t8254_round_name (flags));
  hegel_note (tc, buf);

  comedi_8254_cascade_ns_to_timer (t, &ns, flags);

  unsigned d1 = t->next_div1, d2 = t->next_div2;
  snprintf (buf, sizeof buf, "-> d1 %u d2 %u, %u ns", d1, d2, ns);
  hegel_note (tc, buf);
  HEGEL_ASSERT (d1 >= 2 && d1 <= I8254_MAX_COUNT && d2 >= 2 && d2 <= I8254_MAX_COUNT,
                "req %u (osc %u, round %s): divisors %u, %u", req, osc,
                t8254_round_name (flags), d1, d2);
  HEGEL_ASSERT ((uint64_t) ns == (uint64_t) osc * d1 * d2 && ns != 0,
                "period %u != %u * %u * %u = %llu", ns, osc, d1, d2,
                (unsigned long long) osc * d1 * d2);
  if ((flags & CMDF_ROUND_MASK) == CMDF_ROUND_DOWN)
    HEGEL_ASSERT (ns <= req, "round down: req %u -> %u", req, ns);
  /* an achievable period >= req: osc * d * m with d large enough that the
  ** cofactor m = ceil(req / (osc * d)) stays <= 65536 */
  uint64_t d = (uint64_t) (UINT32_MAX / osc) / 65536 + 2;
  uint64_t m = ((uint64_t) req + d * osc - 1) / (d * osc);
  uint64_t up = d * m * osc;
  if ((flags & CMDF_ROUND_MASK) == CMDF_ROUND_UP && d <= I8254_MAX_COUNT
      && m >= 2 && m <= I8254_MAX_COUNT && up <= UINT32_MAX)
    HEGEL_ASSERT (ns >= req, "round up: req %u -> %u, though %llu ns = %u * %llu * %llu is "
                  "achievable", req, ns, (unsigned long long) up, osc, (unsigned long long) d,
                  (unsigned long long) m);
  free (t);
}

int main (void)
{
  hegel_run_test_n (test_8254_cascade_extreme, 500);
  return 0;
}
