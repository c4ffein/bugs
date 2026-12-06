/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* LoadStateExt / UnloadStateExt (riva_hw.c) as a save / restore pair.
** rivafb saves the boot console's state with UnloadStateExt
** (riva_save_state, at first open) and puts it back with LoadStateExt
** (riva_load_state, at last release), so every field Unload saves from a
** register Load programs must come back unchanged.
**
** The fake card is plain memory (a write then a read of the same register
** returns the value), with the VGA CRTC index/data pair emulated, so the
** pair is checked against itself, not against hardware behaviour:
**   run 1: every arch, the fields both functions handle at the same
**          register: CR19/1A/25/28/2D/1B/20/30/31/2F/39 (8 bits),
**          general, vpll / pllsel (CRT), vpll2 (two heads), scale (flat
**          panel), config (NV3/NV4), offset0..3 / pitch0..3 (NV3, NV4,
**          NV10), head / head2 / crtcOwner (two heads), extra,
**          cursorConfig, dither (flat panel);
**   run 2: NV20 / NV30 offset0..3 / pitch0..3 on their own (Load programs
**          them at PGRAPH 0x820 / 0x850 on these archs, Unload saves
**          0x640 / 0x670), so a mismatch there doesn't hide run 1.
** Both runs also catch (ASan) any register access outside the 16 MB BAR0
** or the NV3 32 KB PRAMIN mapping, for every depth's fixed tables. */
#include "riva_harness.h"

static int want_nv2x;

static void draw_state (hegel_testcase *tc, RIVA_HW_STATE *st)
{
  static const U032 bpps[] = { 8, 15, 16, 24, 32 };
  U032 *w = (U032 *) st;
  size_t i;
  for (i = 0; i < sizeof *st / sizeof (U032); i++)
    w[i] = (U032) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  st->bpp = bpps[hegel_draw_int (tc, 0, 4)];
}

#define EQ8(field) \
  HEGEL_ASSERT ((a.field & 0xFF) == (b.field & 0xFF), #field ": loaded 0x%02x, saved 0x%02x", \
                a.field & 0xFF, b.field & 0xFF)
#define EQ32(field) \
  HEGEL_ASSERT (a.field == b.field, #field ": loaded 0x%08x, saved 0x%08x", a.field, b.field)

static void test_roundtrip (hegel_testcase *tc)
{
  struct riva_fake f;
  RIVA_HW_STATE a, b;
  RIVA_HW_INST *chip;
  U032 arch;
  unsigned chipset;
  int fp;
  char note[200];


  chipset = riva_draw_chipset (tc, &arch);

  if (want_nv2x)
    hegel_assume (tc, arch == NV_ARCH_20 || arch == NV_ARCH_30);
  riva_fake_open (&f, arch, chipset);
  riva_draw_straps (tc, &f);
  fp = hegel_draw_int (tc, -1, 1);
  f.par.FlatPanel = fp;
  riva_fake_setup (&f);
  chip = &f.par.riva;

  draw_state (tc, &a);
  memset (&b, 0, sizeof b);
  snprintf (note, sizeof note, "%s chipset 0x%08x FlatPanel %d -> flatPanel %u twoHeads %d "
            "SecondCRTC %d bpp %u", riva_arch_name (arch), chipset, fp, chip->flatPanel,
            chip->twoHeads, f.par.SecondCRTC, a.bpp);
  hegel_note (tc, note);

  chip->LoadStateExt (chip, &a);
  HEGEL_ASSERT (chip->CurrentState == &a, "CurrentState not set");
  chip->UnloadStateExt (chip, &b);

  if (want_nv2x) {
    EQ32 (offset0); EQ32 (offset1); EQ32 (offset2); EQ32 (offset3);
    EQ32 (pitch0); EQ32 (pitch1); EQ32 (pitch2); EQ32 (pitch3);
    riva_fake_close (&f);
    return;
  }

  EQ8 (repaint0); EQ8 (repaint1); EQ8 (screen); EQ8 (pixel); EQ8 (horiz);
  EQ8 (arbitration0); EQ8 (arbitration1); EQ8 (cursor0); EQ8 (cursor1); EQ8 (cursor2);
  EQ8 (interlace);
  EQ32 (general);
  if (!chip->flatPanel) {
    EQ32 (vpll); EQ32 (pllsel);
    if (chip->twoHeads)
      EQ32 (vpll2);
  } else {
    EQ32 (scale);
  }
  if (arch == NV_ARCH_03 || arch == NV_ARCH_04)
    EQ32 (config);
  if (arch == NV_ARCH_03 || arch == NV_ARCH_04 || arch == NV_ARCH_10) {
    EQ32 (offset0); EQ32 (offset1); EQ32 (offset2); EQ32 (offset3);
    EQ32 (pitch0); EQ32 (pitch1); EQ32 (pitch2); EQ32 (pitch3);
  }
  if (arch >= NV_ARCH_10) {
    if (chip->twoHeads) {
      EQ32 (head); EQ32 (head2); EQ8 (crtcOwner);
    }
    EQ8 (extra);
    EQ32 (cursorConfig);
    if (chip->flatPanel && ((chipset & 0x0ff0) == 0x0110 || (chipset & 0x0ff0) >= 0x0170))
      EQ32 (dither);
  }
  riva_fake_close (&f);
}

int main (void)
{
  int rc = 0;
  want_nv2x = 0;
  rc |= hegel_run_test_result_n (test_roundtrip, 500);
  want_nv2x = 1;
  rc |= hegel_run_test_result_n (test_roundtrip, 200);
  return rc;
}
