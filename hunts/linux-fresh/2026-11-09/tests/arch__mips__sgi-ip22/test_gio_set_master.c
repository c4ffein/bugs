/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* gio_set_master and ip22_gio_set_64bit (arch/mips/sgi-ip22/ip22-gio.c):
** read-modify-write of the MC's GIO64 arbitration word.
** Property: for slots 0/1/2 exactly that slot's MASTER (resp. 64-bit) bit is
** set and every other giopar bit is unchanged; any other slot number leaves
** giopar unchanged.  Calling twice is idempotent. */
#include "gio_sim.h"

static const u32 master_bit[3] = {
  SGIMC_GIOPAR_MASTERGFX, SGIMC_GIOPAR_MASTEREXP0, SGIMC_GIOPAR_MASTEREXP1
};
static const u32 bit64[3] = {
  SGIMC_GIOPAR_GFX64, SGIMC_GIOPAR_EXP064, SGIMC_GIOPAR_EXP164
};

static void test_set_master (hegel_testcase *tc)
{
  struct gio_device gd;
  u32 g0, want;
  int slot, which;

  sim_reset ();
  memset (&gd, 0, sizeof gd);
  g0 = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
  slot = hegel_draw_int (tc, 0, 7);
  which = hegel_draw_bool (tc);
  sim_mc.giopar = g0;
  gd.slotno = (unsigned) slot;

  if (which)
    gio_set_master (&gd);
  else
    ip22_gio_set_64bit (slot);
  want = g0 | (slot < 3 ? (which ? master_bit[slot] : bit64[slot]) : 0);
  HEGEL_ASSERT (sim_mc.giopar == want, "%s slot %d: giopar %08x -> %08x, expected %08x",
                which ? "set_master" : "set_64bit", slot, g0, sim_mc.giopar, want);

  if (which)
    gio_set_master (&gd);
  else
    ip22_gio_set_64bit (slot);
  HEGEL_ASSERT (sim_mc.giopar == want, "second call changed giopar to %08x", sim_mc.giopar);
}

int main (void)
{
  return hegel_run_test_result_n (test_set_master, 500);
}
