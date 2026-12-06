/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* single_thread_different_keys calls n_same_single_set(sign, NKEYS - 1)
** when the CPU has address keys but no generic key (no HWCAP_PACG).
** Property: with nkeys = 4 the function stays inside its VLA vals[nkeys]
** (ASan) and counts the equal pairs among the four address/data keys only,
** keyg ignored.  Reading pac.c: the guard `if (nkeys >= 4) vals[4] = ...`
** writes vals[4] of a 4-element VLA, so this is expected red under ASan. */
#include "pauth_wrap.h"

static void prop (hegel_testcase *tc)
{
  struct signatures s;
  pauth_draw_signatures (tc, &s);
  char buf[256];
  snprintf (buf, sizeof buf, "ia=%#zx ib=%#zx da=%#zx db=%#zx g=%#zx (nkeys=4)",
            s.keyia, s.keyib, s.keyda, s.keydb, s.keyg);
  hegel_note (tc, buf);

  int got = n_same_single_set (&s, NKEYS - 1);
  int want = pauth_model_pairs (&s, NKEYS - 1);
  HEGEL_ASSERT (got == want, "n_same_single_set(.., 4) = %d, expected %d", got, want);
}

int main (void)
{
  hegel_run_test_n (prop, 500);
  return 0;
}
