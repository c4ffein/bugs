/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Property (TAP plan): every phase in the selftest's tests[] table emits
** exactly tests[i].nr_tests results on every path, unless it bails out
** through ksft_exit_*().  main() sums nr_tests into ksft_set_plan(), so a
** phase that emits fewer results makes the run report "Planned tests !=
** run tests" and ksft_finished() fail, hiding which check actually broke.
**
** Paths are reached by fault injection: any prctl call may fail with a drawn
** errno, the sysctl file may fail to open or to write.  Phases run in the
** table's order; test_dereference and test_tagged_addr_abi (indices 1 and 4)
** dereference tagged pointers and are not run on this host (see pm_fake.h).
**
** test_fork_exec() returns after a single ksft_test_result_error() when its
** setup fails, but is planned for 2. */
#include "pm_fake.h"
#include "riscv/abi/pointer_masking.c"
#undef main

static void test_plan (hegel_testcase *tc)
{
  FK_RESET ();
  fk.supm = 1;
  fk.have7 = hegel_draw_bool (tc);
  fk.have16 = fk.have7 ? hegel_draw_bool (tc) : 1;
  /* sparse fault mask over the first 64 prctl calls */
  int nfaults = hegel_draw_int (tc, 0, 3);
  for (int i = 0; i < nfaults; i++)
    fk.prctl_fail_mask |= 1ull << hegel_draw_int (tc, 0, 63);
  static const int errnos[] = { EINVAL, EPERM, EFAULT, EBUSY };
  fk.fail_errno = errnos[hegel_draw_int (tc, 0, 3)];
  fk.open_fails = hegel_draw_int (tc, 0, 4) == 0;
  fk.pwrite_fails = hegel_draw_int (tc, 0, 4) == 0;

  char note[160];
  snprintf (note, sizeof note, "have7=%d have16=%d fail_mask=%016llx errno=%d open_fails=%d "
            "pwrite_fails=%d", fk.have7, fk.have16, (unsigned long long) fk.prctl_fail_mask,
            fk.fail_errno, fk.open_fails, fk.pwrite_fails);
  hegel_note (tc, note);

  for (unsigned i = 0; i < ARRAY_SIZE (tests); i++) {
    if (i == 1 || i == 4)
      continue;
    unsigned before = ksft_test_num ();
    int calls_before = fk.n_prctl;
    int exited = fk_run (tests[i].test_fn);
    if (exited)
      return;  /* bailed out: the plan no longer applies */
    unsigned emitted = ksft_test_num () - before;
    HEGEL_ASSERT (emitted == tests[i].nr_tests,
                  "phase %u emitted %u results, planned %u (prctl calls %d..%d)", i, emitted,
                  tests[i].nr_tests, calls_before, fk.n_prctl - 1);
  }
}

int main (void)
{
  hegel_run_test_n (test_plan, 1000);
  return 0;
}
