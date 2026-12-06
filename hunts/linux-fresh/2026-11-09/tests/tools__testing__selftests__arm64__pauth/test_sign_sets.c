/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract of sign_specific / sign_all: sign_all fills all five fields with
** the matching key's signature of val; sign_specific fills the four
** address/data keys the same way and leaves keyg untouched (pac.c's tests
** call it on CPUs without the generic key, where keyg must not be signed).
** The sign helpers are the software stand-ins of shim/pauth_wrap.h. */
#include "pauth_wrap.h"

static void prop (hegel_testcase *tc)
{
  size_t val = (size_t) hegel_draw_u64 (tc, 0, UINT64_MAX);
  size_t sentinel = (size_t) hegel_draw_u64 (tc, 0, UINT64_MAX);
  struct signatures all, spec;
  memset (&all, 0, sizeof all);
  memset (&spec, 0, sizeof spec);
  spec.keyg = sentinel;

  sign_all (&all, val);
  sign_specific (&spec, val);

  HEGEL_ASSERT (all.keyia == keyia_sign (val), "sign_all keyia");
  HEGEL_ASSERT (all.keyib == keyib_sign (val), "sign_all keyib");
  HEGEL_ASSERT (all.keyda == keyda_sign (val), "sign_all keyda");
  HEGEL_ASSERT (all.keydb == keydb_sign (val), "sign_all keydb");
  HEGEL_ASSERT (all.keyg  == keyg_sign (val),  "sign_all keyg");
  HEGEL_ASSERT (spec.keyg == sentinel, "sign_specific wrote keyg");
  HEGEL_ASSERT (n_same (&all, &spec, NKEYS - 1) == NKEYS - 1,
                "sign_specific and sign_all disagree on the address/data keys");
}

int main (void)
{
  hegel_run_test_n (prop, 500);
  return 0;
}
