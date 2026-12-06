/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_cascade_ns_to_timer (drivers/comedi/drivers/comedi_8254.c):
** the two cascaded divisors for a pacer period, differential against a
** brute-force search, for requests of 4..5000 time-base periods.
**
** The achievable periods are osc * d1 * d2 with 2 <= d1, d2 <= 65536; for
** n = d1 * d2 <= 5000 that is every composite n >= 4.  So (computed here
** independently):
**   glb = osc * (largest composite n with osc * n <= req)
**   lub = osc * (smallest composite n with osc * n >= req)
** Properties:
**  - round down -> glb, round up -> lub, nearest (and UP_NEXT) -> the closer
**    one (glb on a tie, as the code breaks ties);
**  - next_div1, next_div2 are in [2, 65536] and the period is exactly
**    osc * next_div1 * next_div2;
**  - idempotence: asking again for the period just returned gives the same
**    period and the same divisor product (the early-exit path);
**  - the current divisors are not touched until update_divisors, which then
**    copies the next ones (masked to 16 bits). */
#include "t8254_common.h"

static int is_composite (uint64_t n)
{
  uint64_t p;
  if (n < 4)
    return 0;
  for (p = 2; p * p <= n; p++)
    if (n % p == 0)
      return 1;
  return 0;
}

static void test_8254_cascade_diff (hegel_testcase * tc)
{
  char buf[200];
  unsigned osc = t8254_draw_osc (tc);
  unsigned flags = t8254_draw_flags (tc);
  unsigned req = (unsigned) hegel_draw_u64 (tc, 4ull * osc, 5000ull * osc);
  struct comedi_8254 * t = t8254_bare (osc);
  t->divisor = 3; t->divisor1 = 5; t->divisor2 = 7;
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
  HEGEL_ASSERT (t->divisor == 3 && t->divisor1 == 5 && t->divisor2 == 7,
                "current divisors changed before update_divisors");

  uint64_t n_lo = req / osc, n_hi = (req + (uint64_t) osc - 1) / osc;
  while (!is_composite (n_lo)) n_lo--;          /* n_lo >= 4 since req >= 4 * osc */
  while (!is_composite (n_hi)) n_hi++;
  uint64_t glb = n_lo * osc, lub = n_hi * osc, want;
  switch (flags & CMDF_ROUND_MASK) {
  case CMDF_ROUND_DOWN: want = glb; break;
  case CMDF_ROUND_UP:   want = lub; break;
  default:              want = (lub - req < req - glb) ? lub : glb; break;
  }
  HEGEL_ASSERT ((uint64_t) ns == want, "req %u round %s: got %u, best is %llu (glb %llu lub %llu)",
                req, t8254_round_name (flags), ns, (unsigned long long) want,
                (unsigned long long) glb, (unsigned long long) lub);

  /* idempotence */
  unsigned ns2 = ns;
  comedi_8254_cascade_ns_to_timer (t, &ns2, flags);
  HEGEL_ASSERT (ns2 == ns && (uint64_t) t->next_div1 * t->next_div2 == (uint64_t) d1 * d2,
                "asking again for %u ns gave %u ns (d1 %u d2 %u)", ns, ns2, t->next_div1,
                t->next_div2);

  comedi_8254_update_divisors (t);
  HEGEL_ASSERT (t->divisor1 == (t->next_div1 & 0xffff) && t->divisor2 == (t->next_div2 & 0xffff)
                && t->divisor == (t->next_div & 0xffff),
                "update_divisors: %u %u %u from %u %u %u", t->divisor, t->divisor1, t->divisor2,
                t->next_div, t->next_div1, t->next_div2);
  free (t);
}

int main (void)
{
  hegel_run_test_n (test_8254_cascade_diff, 2000);
  return 0;
}
