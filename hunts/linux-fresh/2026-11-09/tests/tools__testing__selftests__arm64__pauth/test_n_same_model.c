/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* n_same(old, new, nkeys) counts the keys whose full signed value is the
** same in two signature sets (exec_changed_keys asserts it reaches 0).
** Property: it is the number of equal fields among ia, ib, da, db, plus g
** only when nkeys == NKEYS; it is symmetric in old/new. */
#include "pauth_wrap.h"

static void prop (hegel_testcase *tc)
{
  struct signatures a, b;
  pauth_draw_signatures (tc, &a);
  b = a;
  size_t *fb[5] = { &b.keyia, &b.keyib, &b.keyda, &b.keydb, &b.keyg };
  for (int i = 0; i < 5; i++)
    if (hegel_draw_bool (tc))
      *fb[i] ^= (size_t) hegel_draw_u64 (tc, 1, UINT64_MAX);   /* nonzero: differs */
  int nkeys = hegel_draw_bool (tc) ? NKEYS : NKEYS - 1;

  size_t va[5] = { a.keyia, a.keyib, a.keyda, a.keydb, a.keyg };
  size_t vb[5] = { b.keyia, b.keyib, b.keyda, b.keydb, b.keyg };
  int want = 0;
  for (int i = 0; i < nkeys; i++)
    want += va[i] == vb[i];

  int got = n_same (&a, &b, nkeys);
  int rev = n_same (&b, &a, nkeys);
  HEGEL_ASSERT (got == want, "n_same(nkeys=%d) = %d, expected %d", nkeys, got, want);
  HEGEL_ASSERT (got == rev, "n_same not symmetric: %d vs %d", got, rev);
  HEGEL_ASSERT (n_same (&a, &a, nkeys) == nkeys, "n_same(a, a, %d) != %d", nkeys, nkeys);
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
