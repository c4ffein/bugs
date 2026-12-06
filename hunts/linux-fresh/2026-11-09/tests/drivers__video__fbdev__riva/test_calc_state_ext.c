/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* CalcStateExt (riva_hw.c), the mode-set calculator riva_load_video_mode()
** calls, on a fake card set up the way rivafb_probe() does (any chipset
** rivafb binds, any strap registers, plausible memory / core PLLs).
**
** Properties, for depth 8/15/16/32, any width / height a mode can have
** and pixel clocks 12..400 MHz:
**   - it returns (within 5 s) 0 exactly when CalcVClock finds a PLL
**     setting, -EINVAL otherwise;
**   - on success the arbitration outputs (CR1B burst, CR20 low-water
**     mark) were assigned, not left at what the caller's state held:
**     rivafb copies a template into the state first, so a skipped
**     assignment programs the template's values (0 / 0) into the FIFO;
**   - on success they fit their registers (burst code <= 7, lwm <= 255);
**   - vpll packs the M / N / P CalcVClock chose; pitch0..3 =
**     bytes-per-pixel * width; pixel = min(bytes-per-pixel, 3). */
#include "riva_harness.h"

#define SENTINEL 0xA5A5A5A5u

static void test_calc_state_ext (hegel_testcase *tc)
{
  struct riva_fake f;
  RIVA_HW_STATE st;
  U032 arch;
  unsigned chipset = riva_draw_chipset (tc, &arch);
  static const int bpps[] = { 8, 15, 16, 32 };
  int bpp, width, hdisp, height, dot, rc, vok, vclk = 0, m = 0, n = 0, p = 0, depth;
  unsigned crystal;
  char note[256];

  riva_fake_open (&f, arch, chipset);
  riva_draw_straps (tc, &f);
  riva_fake_setup (&f);
  crystal = f.par.riva.CrystalFreqKHz;
  /* clocks the arbitration code reads at mode-set time */
  riva_wr32 (&f, 0x00680504, riva_draw_pll (tc, crystal, 50000, 300000));   /* MPLL */
  riva_wr32 (&f, 0x00680500, riva_draw_pll (tc, crystal, 50000, 300000));   /* NVPLL */

  bpp = bpps[hegel_draw_int (tc, 0, 3)];
  width = 8 * hegel_draw_int (tc, 40, 512);         /* xres_virtual 320..4096 */
  hdisp = 8 * hegel_draw_int (tc, 40, width / 8);   /* xres <= xres_virtual */
  height = hegel_draw_int (tc, 200, 4096);
  dot = hegel_draw_int (tc, 12000, 400000);
  depth = (bpp + 1) / 8;

  snprintf (note, sizeof note, "%s chipset 0x%08x crystal %u straps PFB0 0x%08x | bpp %d "
            "width %d xres %d height %d dotClock %d MPLL 0x%08x NVPLL 0x%08x",
            riva_arch_name (arch), chipset, crystal, riva_rd32 (&f, 0x00100000), bpp, width,
            hdisp, height, dot, riva_rd32 (&f, 0x00680504), riva_rd32 (&f, 0x00680500));
  hegel_note (tc, note);

  memset (&st, 0, sizeof st);
  st.arbitration0 = SENTINEL;
  st.arbitration1 = SENTINEL;

  alarm (5);
  rc = CalcStateExt (&f.par.riva, &st, f.par.pdev, bpp, width, hdisp, height, dot);
  alarm (0);

  vok = CalcVClock (dot, &vclk, &m, &n, &p, &f.par.riva);
  HEGEL_ASSERT ((rc == 0) == (vok != 0), "CalcStateExt returned %d, CalcVClock found %d", rc, vok);
  HEGEL_ASSERT (rc == 0 || rc == -EINVAL, "unexpected return %d", rc);
  if (rc != 0) {
    riva_fake_close (&f);
    return;
  }

  HEGEL_ASSERT (st.arbitration0 != SENTINEL && st.arbitration1 != SENTINEL,
                "%s: mode accepted but arbitration not computed (burst 0x%08x, lwm 0x%08x "
                "kept from the caller's state) at vclk %d bpp %d", riva_arch_name (arch),
                st.arbitration0, st.arbitration1, vclk, bpp);
  HEGEL_ASSERT (st.arbitration0 <= 7, "burst code %u", st.arbitration0);
  HEGEL_ASSERT (st.arbitration1 <= 255, "lwm %u does not fit CR20", st.arbitration1);
  HEGEL_ASSERT (st.vpll == (((U032) p << 16) | ((U032) n << 8) | (U032) m),
                "vpll 0x%08x, CalcVClock chose M=%d N=%d P=%d", st.vpll, m, n, p);
  HEGEL_ASSERT (st.pitch0 == (U032) (depth * width) && st.pitch3 == st.pitch0,
                "pitch %u for %d bytes/pixel * %d", st.pitch0, depth, width);
  HEGEL_ASSERT (st.pixel == (U032) (depth > 2 ? 3 : depth), "pixel %u", st.pixel);
  HEGEL_ASSERT (st.bpp == (U032) bpp && st.width == (U032) width && st.height == (U032) height,
                "mode parameters not saved");
  riva_fake_close (&f);
}

int main (void)
{
  hegel_run_test_n (test_calc_state_ext, 1000);
  return 0;
}
