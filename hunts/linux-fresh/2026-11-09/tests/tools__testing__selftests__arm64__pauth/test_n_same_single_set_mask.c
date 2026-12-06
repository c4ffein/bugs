/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Metamorphic: n_same_single_set compares PAC fields only (the comment in
** pac.c: bits 55 and above stay untouched, VA is 48 bits).  Flipping any
** bits outside PAC_MASK in any of the five values must not change the
** count; flipping bits inside it on one value may. */
#include "pauth_wrap.h"

static void prop (hegel_testcase *tc)
{
  struct signatures s, t;
  pauth_draw_signatures (tc, &s);
  t = s;
  size_t *f[5] = { &t.keyia, &t.keyib, &t.keyda, &t.keydb, &t.keyg };
  for (int i = 0; i < 5; i++) {
    uint64_t flip = hegel_draw_u64 (tc, 0, UINT64_MAX);
    *f[i] ^= (size_t) (flip & ~(uint64_t) PAC_MASK);
  }
  int a = n_same_single_set (&s, NKEYS);
  int b = n_same_single_set (&t, NKEYS);
  HEGEL_ASSERT (a == b, "count changed from %d to %d when only non-PAC bits changed", a, b);
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
