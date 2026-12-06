/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* andes_errata_patch_func called a sequence of times (boot CPU, then modules, then
** possibly again), CMO enabled.  Against a model of errata_probe_iocp's `done` flag:
** only the FIRST call made at RISCV_ALTERNATIVES_BOOT probes (whatever its ids, it
** sets done); non-boot stages never consume the one-shot.  So over the whole
** sequence: at most one SBI call, made iff the first boot-stage call had AX45MP ids;
** at most one riscv_noncoherent_supported(), and riscv_cbom_block_size == 1 exactly
** when it happened. */
#define CONFIG_ERRATA_ANDES_CMO 1
#include "andes_harness.h"

static void
test_probe_once (hegel_testcase *tc)
{
  long err, val;
  draw_sbiret (tc, &err, &val);
  stub_reset (err, val);

  int n = HEGEL_DRAW_INT (1, 8);
  int model_done = 0, model_ecalls = 0, model_noncoh = 0;
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (int i = 0; i < n; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    unsigned long archid = draw_archid (tc);
    unsigned long impid = draw_impid (tc);
    unsigned int stage = draw_stage (tc);
    hegel_stop_span (tc, 0);

    char msg[160];
    snprintf (msg, sizeof msg, "call %d: archid=%#lx impid=%#lx stage=%u", i, archid,
              impid, stage);
    hegel_note (tc, msg);

    andes_errata_patch_func (NULL, NULL, archid, impid, stage);

    if (stage == RISCV_ALTERNATIVES_BOOT && !model_done) {
      model_done = 1;
      if (archid == 0x8000000000008a45UL && impid == 0x500UL) {
        model_ecalls++;
        if (err == 0 && val != 0)
          model_noncoh++;
      }
    }
    HEGEL_ASSERT (stub_ecall_calls == model_ecalls, "after call %d: %d SBI calls, model %d",
                  i, stub_ecall_calls, model_ecalls);
    HEGEL_ASSERT (stub_noncoherent_calls == model_noncoh,
                  "after call %d: %d noncoherent calls, model %d", i,
                  stub_noncoherent_calls, model_noncoh);
  }
  hegel_stop_span (tc, 0);

  HEGEL_ASSERT (stub_ecall_calls <= 1, "SBI probe ran %d times", stub_ecall_calls);
  HEGEL_ASSERT ((riscv_cbom_block_size == 1) == (model_noncoh == 1),
                "cbom block size %u, noncoherent declared %d", riscv_cbom_block_size,
                model_noncoh);
}

int
main (void)
{
  hegel_run_test_n (test_probe_once, 1500);
  return 0;
}
