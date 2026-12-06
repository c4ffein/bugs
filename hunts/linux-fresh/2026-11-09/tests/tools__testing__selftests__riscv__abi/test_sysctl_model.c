/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* test_tagged_addr_abi_sysctl() against the kernel model, after test_pmlen()
** has set min_pmlen as in a real run.
**
** 1. On a correct kernel both of its results pass ("sysctl disabled":
**    enabling the ABI fails with EINVAL while abi.tagged_addr_disabled=1;
**    "sysctl enabled": it succeeds with 0).
** 2. Afterwards the task is back at PMLEN 0 with the ABI off (the phase's own
**    cleanup), and abi.tagged_addr_disabled holds the value it had before the
**    selftest touched it: a selftest must leave the system's configuration
**    as it found it.  The phase writes '1' then '0' and never restores, so a
**    system configured with tagged_addr_disabled=1 comes out with the
**    tagged-address ABI re-enabled for every process. */
#include "pm_fake.h"
#include "riscv/abi/pointer_masking.c"
#undef main

static void test_sysctl (hegel_testcase *tc)
{
  FK_RESET ();
  fk.supm = 1;
  fk.have7 = hegel_draw_bool (tc);
  fk.have16 = fk.have7 ? hegel_draw_bool (tc) : 1;
  int initial = hegel_draw_bool (tc);
  fk.sysctl_disabled = initial;

  char note[96];
  snprintf (note, sizeof note, "have7=%d have16=%d tagged_addr_disabled=%d at start", fk.have7,
            fk.have16, initial);
  hegel_note (tc, note);

  HEGEL_ASSERT (!fk_run (test_pmlen), "test_pmlen bailed out on supported hardware");
  HEGEL_ASSERT (ksft_get_fail_cnt () == 0, "test_pmlen failed on a correct kernel");
  unsigned before_pass = ksft_get_pass_cnt ();
  unsigned before_num = ksft_test_num ();

  HEGEL_ASSERT (!fk_run (test_tagged_addr_abi_sysctl), "sysctl phase bailed out");
  HEGEL_ASSERT (ksft_test_num () - before_num == 2, "%u results, 2 planned",
                ksft_test_num () - before_num);
  HEGEL_ASSERT (ksft_get_pass_cnt () - before_pass == 2,
                "%u of 2 sysctl checks passed on a correct kernel (fail %d)",
                ksft_get_pass_cnt () - before_pass, ksft_get_fail_cnt ());
  HEGEL_ASSERT (fk.envcfg_pmlen == 0 && fk.mm_pmlen == 0, "left PMLEN=%d ABI=%d after cleanup",
                fk.envcfg_pmlen, fk.mm_pmlen != 0);
  HEGEL_ASSERT (fk.sysctl_disabled == initial,
                "abi.tagged_addr_disabled was %d before the selftest, %d after", initial,
                fk.sysctl_disabled);
}

int main (void)
{
  hegel_run_test_n (test_sysctl, 200);
  return 0;
}
