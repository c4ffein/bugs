/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Property (kselftest convention): on a system without user pointer masking
** (no Supm extension, or Supm with neither PMLEN 7 nor 16 implemented), the
** selftest reports SKIP, not FAIL, and never a "not ok" line: every PR_SET
** there fails with EINVAL, which is the documented "unsupported" answer.
**
** test_pmlen() turns each EINVAL into skips (good) but then calls
** ksft_exit_fail_msg("Failed to enable pointer masking") when max_pmlen
** stayed 0, so the whole selftest fails on RISC-V hardware that simply lacks
** the feature.  Also checked: 51 results were emitted before bailing out,
** and none of them is a fail. */
#include "pm_fake.h"
#include "riscv/abi/pointer_masking.c"
#undef main

static void test_absent (hegel_testcase *tc)
{
  FK_RESET ();
  fk.supm = hegel_draw_bool (tc);
  fk.have7 = 0;
  fk.have16 = 0;
  fk.sysctl_disabled = hegel_draw_bool (tc);
  hegel_note (tc, fk.supm ? "Supm present, no PMLEN implemented" : "no Supm extension");

  int exited = fk_run (test_pmlen);

  HEGEL_ASSERT (ksft_get_fail_cnt () == 0 && ksft_get_error_cnt () == 0,
                "%d fail / %d error without pointer-masking hardware", ksft_get_fail_cnt (),
                ksft_get_error_cnt ());
  HEGEL_ASSERT (ksft_test_num () == 51, "%u results before exit, 51 planned", ksft_test_num ());
  HEGEL_ASSERT (!exited || fk.exit_code == KSFT_SKIP,
                "selftest exits %d (KSFT_FAIL=%d) where the feature is absent, want KSFT_SKIP=%d",
                fk.exit_code, KSFT_FAIL, KSFT_SKIP);
}

int main (void)
{
  hegel_run_test_n (test_absent, 100);
  return 0;
}
