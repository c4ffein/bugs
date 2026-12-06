/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Boundary: the AX45MP match is exact on both 64-bit ids.  Flipping any one bit of
** marchid or of mimpid (or both) at the boot stage must not probe the firmware or
** change cache state, whatever the firmware would answer; the unflipped pair must
** probe exactly once.  Catches a match done on truncated / masked ids. */
#define CONFIG_ERRATA_ANDES_CMO 1
#include "andes_harness.h"

static void
test_id_bitflip (hegel_testcase *tc)
{
  int which = HEGEL_DRAW_INT (0, 3);   /* 0 none, 1 archid, 2 impid, 3 both */
  unsigned long archid = ANDES_AX45MP_MARCHID, impid = ANDES_AX45MP_MIMPID;
  if (which & 1)
    archid ^= 1UL << HEGEL_DRAW_INT (0, 63);
  if (which & 2)
    impid ^= 1UL << HEGEL_DRAW_INT (0, 63);
  stub_reset (0, 1);   /* firmware says: apply the workaround */

  char msg[120];
  snprintf (msg, sizeof msg, "archid=%#lx impid=%#lx", archid, impid);
  hegel_note (tc, msg);

  andes_errata_patch_func (NULL, NULL, archid, impid, RISCV_ALTERNATIVES_BOOT);

  int want = which == 0;
  HEGEL_ASSERT (stub_ecall_calls == want, "%d SBI calls, expected %d", stub_ecall_calls,
                want);
  HEGEL_ASSERT (stub_noncoherent_calls == want, "%d noncoherent calls, expected %d",
                stub_noncoherent_calls, want);
  HEGEL_ASSERT (riscv_cbom_block_size == (want ? 1u : CBOM_SENTINEL), "cbom %u",
                riscv_cbom_block_size);
}

int
main (void)
{
  hegel_run_test_n (test_id_bitflip, 600);
  return 0;
}
