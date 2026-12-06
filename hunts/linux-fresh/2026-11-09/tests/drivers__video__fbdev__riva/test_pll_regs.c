/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The arbitration wrappers (nv3/nv4/nv10UpdateArbitrationSettings,
** riva_hw.c) decode the memory and core PLLs from PRAMDAC 0x504 / 0x500
** as (N * crystal / M) >> P and divide by the result, with no check.
**
** Robustness, for any 32-bit PLL / PFB cfg1 register contents (a powered-
** down or unprogrammed PLL, a board whose BIOS left M or N zero) and a
** pixel clock CalcVClock can produce:
**   - no division by zero / bad shift (UBSan aborts), no hang (alarm);
**   - nv3: the outputs it always assigns fit their registers (burst code
**     <= 7, lwm <= 255) -- with MCLK decoding to 0, nv3_arb() returns
**     before setting ainfo->converged and nv3CalcArbitration() then reads
**     it uninitialized (the stack is painted first so garbage shows);
**   - nv4/nv10: when they assign the outputs, the same register fit.
** Low severity: these are hardware-provided values. */
#include "riva_harness.h"

static void __attribute__ ((noinline)) paint_stack (void)
{
  volatile unsigned char junk[8192];
  size_t i;
  for (i = 0; i < sizeof junk; i++)
    junk[i] = 0x01;
}

static void test_pll_regs (hegel_testcase *tc)
{
  RIVA_HW_INST chip;
  u32 pramdac[0x600 / 4], pextdev[4], pfb[0x300 / 4];
  static const U032 archs[] = { NV_ARCH_03, NV_ARCH_04, NV_ARCH_10 };
  U032 arch = archs[hegel_draw_int (tc, 0, 2)];
  unsigned vclk = (unsigned) hegel_draw_int (tc, 8000, 350000);
  unsigned depth = 8u << hegel_draw_int (tc, 0, 2);
  unsigned burst = 0xDEADu, lwm = 0xDEADu;
  char note[200];

  memset (&chip, 0, sizeof chip);
  memset (pramdac, 0, sizeof pramdac);
  memset (pextdev, 0, sizeof pextdev);
  memset (pfb, 0, sizeof pfb);
  chip.Architecture = arch;
  chip.CrystalFreqKHz = hegel_draw_int (tc, 0, 1) ? 14318 : 13500;
  chip.PRAMDAC0 = pramdac;
  chip.PEXTDEV = pextdev;
  chip.PFB = pfb;
  pramdac[0x504 / 4] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  pramdac[0x500 / 4] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  pfb[0x200 / 4] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  pfb[0x204 / 4] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  pextdev[0] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);

  snprintf (note, sizeof note, "%s vclk %u depth %u MPLL 0x%08x NVPLL 0x%08x cfg1 0x%08x",
            riva_arch_name (arch), vclk, depth, pramdac[0x504 / 4], pramdac[0x500 / 4],
            pfb[0x204 / 4]);
  hegel_note (tc, note);

  paint_stack ();
  alarm (5);
  switch (arch) {
  case NV_ARCH_03: nv3UpdateArbitrationSettings (vclk, depth, &burst, &lwm, &chip); break;
  case NV_ARCH_04: nv4UpdateArbitrationSettings (vclk, depth, &burst, &lwm, &chip); break;
  default:         nv10UpdateArbitrationSettings (vclk, depth, &burst, &lwm, &chip); break;
  }
  alarm (0);

  if (arch == NV_ARCH_03)
    HEGEL_ASSERT (burst != 0xDEADu && lwm != 0xDEADu, "nv3 left its outputs unassigned");
  if (burst != 0xDEADu || lwm != 0xDEADu) {
    HEGEL_ASSERT (burst <= 7, "burst code %u", burst);
    HEGEL_ASSERT (lwm <= 255, "lwm %u does not fit CR20", lwm);
  }
}

int main (void)
{
  hegel_run_test_n (test_pll_regs, 1000);
  return 0;
}
