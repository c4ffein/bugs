/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Property: on a correct kernel (the model of arch/riscv/kernel/process.c in
** pm_fake.h) with pointer masking available, test_pmlen() passes all of its
** 17 * 3 = 51 planned results, emits exactly 51, does not bail out, and
** leaves min_pmlen / max_pmlen at the smallest / largest PMLEN the hardware
** supports (the values the later phases set and dereference with).
**
** Hardware drawn: PMLEN 7 and/or 16 (at least one), plus the sysctl and the
** MM_CONTEXT_LOCK_PMLEN bit, which must not matter with the ABI off. */
#include "pm_fake.h"
#include "riscv/abi/pointer_masking.c"
#undef main

static void test_model (hegel_testcase *tc)
{
  FK_RESET ();
  fk.supm = 1;
  fk.have7 = hegel_draw_bool (tc);
  fk.have16 = fk.have7 ? hegel_draw_bool (tc) : 1;
  fk.sysctl_disabled = hegel_draw_bool (tc);
  fk.locked = hegel_draw_bool (tc);

  char note[96];
  snprintf (note, sizeof note, "have7=%d have16=%d sysctl_disabled=%d locked=%d", fk.have7,
            fk.have16, fk.sysctl_disabled, fk.locked);
  hegel_note (tc, note);

  int exited = fk_run (test_pmlen);

  int want_min = fk.have7 ? 7 : 16;
  int want_max = fk.have16 ? 16 : 7;
  HEGEL_ASSERT (!exited, "test_pmlen bailed out (exit %d)", fk.exit_code);
  HEGEL_ASSERT (ksft_test_num () == 51, "%u results, 51 planned", ksft_test_num ());
  HEGEL_ASSERT (ksft_get_fail_cnt () == 0 && ksft_get_error_cnt () == 0,
                "%d fail / %d error on a correct kernel", ksft_get_fail_cnt (),
                ksft_get_error_cnt ());
  /* requests 0..max are satisfiable (3 passes each); larger ones get EINVAL
  ** from the kernel, which the selftest reports as 3 skips */
  int want_pass = 3 * (want_max + 1);
  HEGEL_ASSERT (ksft_get_pass_cnt () == want_pass && ksft_get_xskip_cnt () == 51 - want_pass,
                "%d pass / %d skip, want %d / %d", ksft_get_pass_cnt (), ksft_get_xskip_cnt (),
                want_pass, 51 - want_pass);
  HEGEL_ASSERT (min_pmlen == want_min, "min_pmlen=%d, smallest supported is %d", min_pmlen,
                want_min);
  HEGEL_ASSERT (max_pmlen == want_max, "max_pmlen=%d, largest supported is %d", max_pmlen,
                want_max);
}

int main (void)
{
  hegel_run_test_n (test_model, 300);
  return 0;
}
