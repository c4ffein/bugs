/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* RivaGetConfig (riva_hw.c) against riva_get_memlen / riva_get_maxdclk
** (nv_driver.c): two copies of the same strap decoding.  rivafb sizes the
** framebuffer with riva_get_memlen() (smem_len) while riva_hw.c places
** the hardware cursor from RamAmountKBytes (CursorStart), so the two must
** agree on every board.
**
** Properties, for every chipset rivafb binds and any strap registers:
**   - RivaGetConfig returns 0 and sets every chip method;
**   - riva_get_memlen() == RamAmountKBytes, riva_get_maxdclk() ==
**     RamBandwidthKBytesPerSec (differential);
**   - RamAmountKBytes >= 1024, crystal is 13500, 14318 or 27000 (27000
**     only on NV17+ families), MaxVClock is 256000 (NV3) / 350000;
**   - NV10+: CursorStart == (RamAmountKBytes - 128) * 1024, inside VRAM
**     with room for the 128 KB it reserves. */
#include "riva_harness.h"

static void test_getconfig (hegel_testcase *tc)
{
  struct riva_fake f;
  RIVA_HW_INST *chip;
  U032 arch;
  unsigned chipset = riva_draw_chipset (tc, &arch);
  unsigned long memlen, dclk;
  char note[200];

  riva_fake_open (&f, arch, chipset);
  riva_draw_straps (tc, &f);
  snprintf (note, sizeof note, "%s chipset 0x%08x PMC0 0x%08x PFB0 0x%08x PFB20C 0x%08x "
            "PEXTDEV0 0x%08x", riva_arch_name (arch), chipset, riva_rd32 (&f, 0),
            riva_rd32 (&f, 0x00100000), riva_rd32 (&f, 0x0010020C), riva_rd32 (&f, 0x00101000));
  hegel_note (tc, note);

  riva_fake_setup (&f);                 /* riva_common_setup -> RivaGetConfig */
  chip = &f.par.riva;
  HEGEL_ASSERT (RivaGetConfig (chip, f.par.pdev, chipset) == 0, "RivaGetConfig failed");
  HEGEL_ASSERT (chip->Busy && chip->LoadStateExt && chip->UnloadStateExt && chip->SetStartAddress
                && chip->SetSurfaces2D && chip->SetSurfaces3D && chip->ShowHideCursor
                && chip->LockUnlock, "a chip method is NULL");
  HEGEL_ASSERT (chip->Chipset == chipset, "Chipset 0x%08x", chip->Chipset);

  memlen = riva_get_memlen (&f.par);
  dclk = riva_get_maxdclk (&f.par);
  HEGEL_ASSERT (memlen == chip->RamAmountKBytes,
                "riva_get_memlen %lu KB, RivaGetConfig RamAmountKBytes %u KB", memlen,
                chip->RamAmountKBytes);
  HEGEL_ASSERT (dclk == chip->RamBandwidthKBytesPerSec,
                "riva_get_maxdclk %lu, RivaGetConfig RamBandwidthKBytesPerSec %u", dclk,
                chip->RamBandwidthKBytesPerSec);
  HEGEL_ASSERT (chip->RamAmountKBytes >= 1024, "RamAmountKBytes %u", chip->RamAmountKBytes);
  HEGEL_ASSERT (chip->CrystalFreqKHz == 13500 || chip->CrystalFreqKHz == 14318
                || chip->CrystalFreqKHz == 27000, "crystal %u", chip->CrystalFreqKHz);
  if (chip->CrystalFreqKHz == 27000)
    HEGEL_ASSERT (arch >= NV_ARCH_10 && (chipset & 0x0ff0) >= 0x0170,
                  "27 MHz crystal on family 0x%04x", chipset & 0x0ff0);
  HEGEL_ASSERT (chip->MaxVClockFreqKHz == (arch == NV_ARCH_03 ? 256000u : 350000u),
                "MaxVClock %u", chip->MaxVClockFreqKHz);
  if (arch >= NV_ARCH_10) {
    uint64_t vram = (uint64_t) chip->RamAmountKBytes * 1024;
    HEGEL_ASSERT (chip->CursorStart == (chip->RamAmountKBytes - 128) * 1024,
                  "CursorStart 0x%x", chip->CursorStart);
    HEGEL_ASSERT ((uint64_t) chip->CursorStart + 128 * 1024 <= vram,
                  "cursor area 0x%x + 128 KB beyond %llu bytes of VRAM", chip->CursorStart,
                  (unsigned long long) vram);
  }
  riva_fake_close (&f);
}

int main (void)
{
  hegel_run_test_n (test_getconfig, 1000);
  return 0;
}
