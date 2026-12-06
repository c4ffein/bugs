/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ax45mp_iocp_sw_workaround (static, reached by including errata.c): it issues exactly
** one SBI call to the Andes vendor extension (EID 0x0900031E) with function id 1
** (IOCP_SW_WORKAROUND) and all six arguments zero, and returns `error ? 0 : value`
** for every sbiret the firmware can hand back (including negative values and
** non-standard error codes). */
#define CONFIG_ERRATA_ANDES_CMO 1
#include "andes_harness.h"

static void
test_ecall_args (hegel_testcase *tc)
{
  long err, val;
  draw_sbiret (tc, &err, &val);
  stub_reset (err, val);

  long got = ax45mp_iocp_sw_workaround ();

  HEGEL_ASSERT (stub_ecall_calls == 1, "%d SBI calls, expected 1", stub_ecall_calls);
  HEGEL_ASSERT (stub_ecall_ext == 0x0900031E, "extension id %#lx",
                (unsigned long) stub_ecall_ext);
  HEGEL_ASSERT (stub_ecall_fid == 1, "function id %ld", stub_ecall_fid);
  for (int i = 0; i < 6; i++)
    HEGEL_ASSERT (stub_ecall_a[i] == 0, "a%d = %#lx, expected 0", i, stub_ecall_a[i]);
  long want = err ? 0 : val;
  HEGEL_ASSERT (got == want, "sbiret {%ld,%ld}: returned %ld, expected %ld",
                err, val, got, want);
}

int
main (void)
{
  hegel_run_test_n (test_ecall_args, 1000);
  return 0;
}
