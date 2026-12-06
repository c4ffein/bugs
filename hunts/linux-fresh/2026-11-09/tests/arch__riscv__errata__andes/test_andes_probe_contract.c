/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* andes_errata_patch_func, one call, CMO enabled.  Contract from the code's comments:
** the IOCP SBI probe runs only at RISCV_ALTERNATIVES_BOOT and only on an AX45MP (marchid
** AND mimpid match); the platform is declared non-coherent (riscv_cbom_block_size = 1,
** then riscv_noncoherent_supported()) only when the SBI call succeeded (error == 0) and
** reported a non-zero value.  Anything else leaves both untouched. */
#define CONFIG_ERRATA_ANDES_CMO 1
#include "andes_harness.h"

static void
test_probe_contract (hegel_testcase *tc)
{
  unsigned long archid = draw_archid (tc);
  unsigned long impid = draw_impid (tc);
  unsigned int stage = draw_stage (tc);
  long err, val;
  draw_sbiret (tc, &err, &val);
  stub_reset (err, val);

  char msg[200];
  snprintf (msg, sizeof msg, "archid=%#lx impid=%#lx stage=%u sbiret={%ld,%ld}",
            archid, impid, stage, err, val);
  hegel_note (tc, msg);

  andes_errata_patch_func (NULL, NULL, archid, impid, stage);

  int is_ax45 = archid == 0x8000000000008a45UL && impid == 0x500UL;
  int probes = stage == RISCV_ALTERNATIVES_BOOT && is_ax45;
  int noncoh = probes && err == 0 && val != 0;

  HEGEL_ASSERT (stub_ecall_calls == probes, "sbi_ecall called %d times, expected %d",
                stub_ecall_calls, probes);
  HEGEL_ASSERT (stub_noncoherent_calls == noncoh,
                "riscv_noncoherent_supported called %d times, expected %d",
                stub_noncoherent_calls, noncoh);
  if (noncoh) {
    HEGEL_ASSERT (riscv_cbom_block_size == 1, "cbom block size %u, expected 1",
                  riscv_cbom_block_size);
    HEGEL_ASSERT (stub_cbom_at_noncoherent == 1,
                  "cbom block size was %u when riscv_noncoherent_supported ran (want 1)",
                  stub_cbom_at_noncoherent);
  } else {
    HEGEL_ASSERT (riscv_cbom_block_size == CBOM_SENTINEL,
                  "cbom block size changed to %u without a non-coherent verdict",
                  riscv_cbom_block_size);
  }
}

int
main (void)
{
  hegel_run_test_n (test_probe_contract, 2000);
  return 0;
}
