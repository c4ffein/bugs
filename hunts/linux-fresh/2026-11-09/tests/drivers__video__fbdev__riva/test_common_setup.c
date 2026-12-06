/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* riva_common_setup (nv_driver.c): head selection and register windows.
**
** For every chipset, any straps, any connector-sense register values
** (PRAMDAC 0x52C / 0x608 of both heads), and the module parameters in
** their documented domain (flatpanel -1/0/1, forceCRTC -1/0/1):
**   - SecondCRTC is a boolean, and true only on a chip RivaGetConfig
**     calls two-headed (driving head 1 of a one-head chip programs
**     registers that do not exist);
**   - forceCRTC 0/1 wins on the families that autodetect;
**   - each per-head window is head 0's or exactly head 1's: PCIO = PCIO0
**     + 0x2000 bytes, PCRTC = PCRTC0 + 0x800 words, PRAMDAC = PRAMDAC0 +
**     0x800 words, PDIO = PDIO0 + 0x2000 bytes, all together;
**   - FlatPanel is resolved (never -1 afterwards), flatPanel = FlatPanel>0;
**   - IO is 0x3D0 when MISC bit 0 is set, else 0x3B0;
**   - riva_is_connected() restores the sense registers it pokes (0x52C
**     of each head; run 2 also head 0's 0x608, which the head-1 probe
**     writes through PRAMDAC0 and does not put back). */
#include "riva_harness.h"

static int check_608;

static void test_common_setup (hegel_testcase *tc)
{
  struct riva_fake f;
  RIVA_HW_INST *chip;
  U032 arch;
  unsigned chipset = riva_draw_chipset (tc, &arch);
  int fp = hegel_draw_int (tc, -1, 1), force = hegel_draw_int (tc, -1, 1);
  u32 s52c0, s6080, s52c1, s6081, misc;
  int second, fam;
  char note[200];

  riva_fake_open (&f, arch, chipset);
  riva_draw_straps (tc, &f);
  s52c0 = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  s6080 = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  s52c1 = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  s6081 = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  riva_wr32 (&f, 0x0068052C, s52c0);
  riva_wr32 (&f, 0x00680608, s6080);
  riva_wr32 (&f, 0x0068252C, s52c1);
  riva_wr32 (&f, 0x00682608, s6081);
  misc = f.bar0[0x000C03CC];
  f.par.FlatPanel = fp;
  f.par.forceCRTC = force;

  snprintf (note, sizeof note, "%s chipset 0x%08x flatpanel %d forceCRTC %d 52C 0x%08x/0x%08x "
            "608 0x%08x/0x%08x", riva_arch_name (arch), chipset, fp, force, s52c0, s52c1,
            s6080, s6081);
  hegel_note (tc, note);

  riva_fake_setup (&f);
  chip = &f.par.riva;
  second = f.par.SecondCRTC;
  fam = chipset & 0x0ff0;

  HEGEL_ASSERT (second == 0 || second == 1, "SecondCRTC %d is not a boolean", second);
  HEGEL_ASSERT (!second || chip->twoHeads, "head 1 selected on a one-head chip (family 0x%04x)",
                fam);
  if (force != -1 && (fam == 0x0110 || fam == 0x0170 || fam == 0x0180 || fam == 0x01F0
                      || fam == 0x0250 || fam == 0x0280 || fam >= 0x0300))
    HEGEL_ASSERT (second == force, "forceCRTC %d ignored (SecondCRTC %d)", force, second);

  {
    const volatile u8 *pcio_expect = chip->PCIO0 + (second ? 0x2000 : 0);
    const volatile u8 *pdio_expect = chip->PDIO0 + (second ? 0x2000 : 0);
    const volatile U032 *dac_expect = chip->PRAMDAC0 + (second ? 0x800 : 0);
    HEGEL_ASSERT (chip->PCIO == pcio_expect, "PCIO not head %d's window", second);
    HEGEL_ASSERT (chip->PDIO == pdio_expect, "PDIO not head %d's window", second);
    HEGEL_ASSERT (chip->PRAMDAC == dac_expect, "PRAMDAC not head %d's window", second);
    if (arch != NV_ARCH_03) {           /* NV3's PCRTC is aliased after setup */
      const volatile U032 *crtc_expect = chip->PCRTC0 + (second ? 0x800 : 0);
      HEGEL_ASSERT (chip->PCRTC == crtc_expect, "PCRTC not head %d's window", second);
    }
  }
  HEGEL_ASSERT (f.par.FlatPanel == 0 || f.par.FlatPanel == 1, "FlatPanel %d after setup",
                f.par.FlatPanel);
  HEGEL_ASSERT (chip->flatPanel == (U032) (f.par.FlatPanel > 0), "flatPanel %u, FlatPanel %d",
                chip->flatPanel, f.par.FlatPanel);
  HEGEL_ASSERT (chip->IO == ((misc & 1) ? 0x3D0u : 0x3B0u), "IO 0x%x with MISC 0x%02x", chip->IO,
                misc);
  /* head 1's sense registers are only restored by riva_is_connected(par, 1)
  ** itself; head 0's 0x608 is also rewritten through PRAMDAC0 by the
  ** head-1 probe, so only check the per-head 0x52C values */
  HEGEL_ASSERT (riva_rd32 (&f, 0x0068052C) == s52c0, "head 0 PRAMDAC 0x52C not restored: "
                "0x%08x -> 0x%08x", s52c0, riva_rd32 (&f, 0x0068052C));
  HEGEL_ASSERT (riva_rd32 (&f, 0x0068252C) == s52c1, "head 1 PRAMDAC 0x52C not restored: "
                "0x%08x -> 0x%08x", s52c1, riva_rd32 (&f, 0x0068252C));
  if (check_608)
    HEGEL_ASSERT (riva_rd32 (&f, 0x00680608) == s6080, "head 0 PRAMDAC 0x608 not restored: "
                  "0x%08x -> 0x%08x", s6080, riva_rd32 (&f, 0x00680608));
  riva_fake_close (&f);
}

int main (void)
{
  int rc = 0;
  check_608 = 0;
  rc |= hegel_run_test_result_n (test_common_setup, 1000);
  check_608 = 1;
  rc |= hegel_run_test_result_n (test_common_setup, 500);
  return rc;
  return 0;
}
