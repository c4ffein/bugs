/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* errata.c built WITHOUT CONFIG_ERRATA_ANDES_CMO: andes_errata_patch_func must be inert
** for every sequence of calls, AX45MP or not, any stage, any firmware answer: no SBI
** call, no non-coherent declaration, riscv_cbom_block_size untouched. */
#include "andes_harness.h"

static void
test_cmo_disabled (hegel_testcase *tc)
{
  long err, val;
  draw_sbiret (tc, &err, &val);
  stub_reset (err, val);

  int n = HEGEL_DRAW_INT (1, 6);
  for (int i = 0; i < n; i++) {
    unsigned long archid = draw_archid (tc);
    unsigned long impid = draw_impid (tc);
    unsigned int stage = draw_stage (tc);
    andes_errata_patch_func (NULL, NULL, archid, impid, stage);
  }
  HEGEL_ASSERT (stub_ecall_calls == 0, "%d SBI calls with CMO disabled", stub_ecall_calls);
  HEGEL_ASSERT (stub_noncoherent_calls == 0, "%d noncoherent calls with CMO disabled",
                stub_noncoherent_calls);
  HEGEL_ASSERT (riscv_cbom_block_size == CBOM_SENTINEL, "cbom block size changed to %u",
                riscv_cbom_block_size);
}

int
main (void)
{
  hegel_run_test_n (test_cmo_disabled, 500);
  return 0;
}
