/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Contract of the selftest's set_tagged_addr_ctrl(pmlen, abi) helper, which
** every later phase uses as "configure and verify":
**
**   PR_SET fails with E        -> returns -E
**   PR_SET ok, PR_GET fails E  -> returns -E
**   PR_SET ok, PR_GET == arg   -> returns 0
**   PR_SET ok, PR_GET != arg   -> returns -ENODATA
**
** and it issues at most two prctls (SET then GET).  Kernel state drawn:
** supported PMLENs, sysctl, MM_CONTEXT_LOCK_PMLEN, current PMLEN / ABI;
** requests: PMLEN 0..20 or 127, ABI on/off; the GET may be made to fail. */
#include "pm_fake.h"
#include "riscv/abi/pointer_masking.c"
#undef main

static void test_helper (hegel_testcase *tc)
{
  FK_RESET ();
  fk.supm = hegel_draw_int (tc, 0, 7) != 0;
  fk.have7 = hegel_draw_bool (tc);
  fk.have16 = hegel_draw_bool (tc);
  fk.sysctl_disabled = hegel_draw_bool (tc);
  fk.locked = hegel_draw_bool (tc);
  static const int cur[] = { 0, 7, 16 };
  fk.envcfg_pmlen = cur[hegel_draw_int (tc, 0, 2)];
  fk.mm_pmlen = hegel_draw_bool (tc) ? fk.envcfg_pmlen : 0;
  int pmlen = hegel_draw_bool (tc) ? 127 : hegel_draw_int (tc, 0, 20);
  bool abi = hegel_draw_bool (tc);
  int get_fails = hegel_draw_int (tc, 0, 5) == 0;
  if (get_fails) {
    fk.prctl_fail_mask = 1u << 1;
    fk.fail_errno = hegel_draw_bool (tc) ? EFAULT : EPERM;
  }

  char note[160];
  snprintf (note, sizeof note,
            "supm=%d have7=%d have16=%d sysctl_dis=%d locked=%d cur=%d/%d req=%d abi=%d "
            "get_fails=%d",
            fk.supm, fk.have7, fk.have16, fk.sysctl_disabled, fk.locked, fk.envcfg_pmlen,
            fk.mm_pmlen, pmlen, abi, get_fails);
  hegel_note (tc, note);

  unsigned long arg = (unsigned long) pmlen << FK_SHIFT | (abi ? FK_ENABLE : 0);
  struct fk_kernel after = fk;
  int eff = 0, mm = 0;
  long set_ret = fk_model_set (&fk, arg, &eff, &mm);
  after.envcfg_pmlen = eff;
  after.mm_pmlen = mm;
  long want;
  if (set_ret) want = set_ret;
  else if (get_fails) want = -fk.fail_errno;
  else want = (unsigned long) fk_model_get (&after) == arg ? 0 : -ENODATA;

  int ret = set_tagged_addr_ctrl (pmlen, abi);

  HEGEL_ASSERT (ret == want, "set_tagged_addr_ctrl(%d, %d) = %d, want %ld", pmlen, abi, ret, want);
  HEGEL_ASSERT (fk.n_prctl == (set_ret ? 1 : 2), "%d prctl calls", fk.n_prctl);
  if (set_ret == 0)
    HEGEL_ASSERT (fk.envcfg_pmlen == eff && fk.mm_pmlen == mm, "kernel state %d/%d, want %d/%d",
                  fk.envcfg_pmlen, fk.mm_pmlen, eff, mm);
}

int main (void)
{
  hegel_run_test_n (test_helper, 1000);
  return 0;
}
