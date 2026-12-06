/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* n_same_single_set(sign, NKEYS) counts the pairs of keys whose PAC fields
** collide in one signature set (single_thread_different_keys asserts the
** minimum over 1000 sets is 0).  Property: with all five keys it equals the
** number of equal pairs among the five masked values. */
#include "pauth_wrap.h"

static void prop (hegel_testcase *tc)
{
  struct signatures s;
  pauth_draw_signatures (tc, &s);
  char buf[256];
  snprintf (buf, sizeof buf, "ia=%#zx ib=%#zx da=%#zx db=%#zx g=%#zx",
            s.keyia, s.keyib, s.keyda, s.keydb, s.keyg);
  hegel_note (tc, buf);

  int got = n_same_single_set (&s, NKEYS);
  int want = pauth_model_pairs (&s, NKEYS);
  HEGEL_ASSERT (got == want, "n_same_single_set(.., 5) = %d, expected %d", got, want);
  HEGEL_ASSERT (got >= 0 && got <= 10, "pair count %d outside 0..10", got);
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
