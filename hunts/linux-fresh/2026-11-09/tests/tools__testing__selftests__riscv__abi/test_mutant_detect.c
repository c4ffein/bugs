/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Property (the selftest's job): when the kernel's PR_{SET,GET}_TAGGED_ADDR_CTRL
** deviates from the documented behaviour for some request 0..16 with the ABI
** off, test_pmlen() reports it: at least one "not ok"/error line, or a
** failing exit.
**
** Documented behaviour (arch/riscv/kernel/process.c, and the prctl docs in
** Documentation/arch/riscv/uabi.rst): a request for PMLEN r succeeds with the
** smallest supported PMLEN >= r, and fails with EINVAL only when none exists.
** Mutations (pm_fake.h): GET shows PMLEN 0; GET shows 8 for 7; SET rejects
** requests 1..6; SET rounds 8..16 down to 7; SET rejects request 0.
**
** test_pmlen() maps every PR_SET failure to "skip" and kselftest counts
** skips as success, so a kernel that wrongly rejects a satisfiable request
** (including PMLEN 0, i.e. turning pointer masking off) passes the
** selftest.  Mutations whose effect is invisible on the drawn hardware are
** assumed away. */
#include "pm_fake.h"
#include "riscv/abi/pointer_masking.c"
#undef main

static const char *const mut_name[FK_MUT_COUNT] = {
  "none", "GET shows PMLEN 0", "GET shows 8 for 7", "SET rejects 1..6",
  "SET rounds 8..16 down to 7", "SET rejects 0",
};

/* Does the mutation change any answer for requests 0..16, ABI off? */
static int mutation_visible (const struct fk_kernel *k)
{
  struct fk_kernel good = *k;
  good.mutation = FK_MUT_NONE;
  for (int r = 0; r <= 16; r++) {
    unsigned long arg = (unsigned long) r << FK_SHIFT;
    int e1 = 0, m1 = 0, e2 = 0, m2 = 0;
    long a = fk_model_set (&good, arg, &e1, &m1);
    long b = fk_model_set (k, arg, &e2, &m2);
    if (a != b || e1 != e2) return 1;
    if (a == 0) {
      struct fk_kernel g2 = good, k2 = *k;
      g2.envcfg_pmlen = e1; g2.mm_pmlen = m1;
      k2.envcfg_pmlen = e2; k2.mm_pmlen = m2;
      if (fk_model_get (&g2) != fk_model_get (&k2)) return 1;
    }
  }
  return 0;
}

static void test_detect (hegel_testcase *tc)
{
  FK_RESET ();
  fk.supm = 1;
  fk.have7 = hegel_draw_bool (tc);
  fk.have16 = fk.have7 ? hegel_draw_bool (tc) : 1;
  fk.mutation = hegel_draw_int (tc, 1, FK_MUT_COUNT - 1);
  hegel_assume (tc, mutation_visible (&fk));

  char note[128];
  snprintf (note, sizeof note, "have7=%d have16=%d mutation=%s", fk.have7, fk.have16,
            mut_name[fk.mutation]);
  hegel_note (tc, note);

  int exited = fk_run (test_pmlen);
  int detected = (exited && fk.exit_code != KSFT_PASS) || ksft_get_fail_cnt () > 0
                 || ksft_get_error_cnt () > 0;
  HEGEL_ASSERT (detected, "kernel mutation '%s' passes test_pmlen (%d pass, %d skip)",
                mut_name[fk.mutation], ksft_get_pass_cnt (), ksft_get_xskip_cnt ());
}

int main (void)
{
  hegel_run_test_n (test_detect, 500);
  return 0;
}
