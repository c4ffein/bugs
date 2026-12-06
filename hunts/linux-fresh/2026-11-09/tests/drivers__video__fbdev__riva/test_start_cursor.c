/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Panning and cursor helpers of riva_hw.c, through the chip methods
** RivaGetConfig installs (rivafb_pan_display -> SetStartAddress, the
** cursor code -> ShowHideCursor).
**
** SetStartAddress3 (NV3) spreads the start address over CR0D, CR0C, CR19
** bits 0-4, CR2D bits 5-6 and the attribute controller's pixel pan (reg
** 0x13).  Properties, for every start address inside VRAM and any prior
** CR19 / CR2D contents:
**   - decoding the CRTC registers gives back start >> 2;
**   - the CR19 / CR2D bits it does not own are preserved;
**   - the last attribute write is index 0x13 then (start & 3) << 1.
** SetStartAddress (NV4+): PCRTC 0x800 reads back start.
** ShowHideCursor: returns the previous visibility, CR31 and
** CurrentState->cursor1 carry the new one, the other bits untouched. */
#include "riva_harness.h"

static void test_start_address (hegel_testcase *tc)
{
  struct riva_fake f;
  RIVA_HW_INST *chip;
  U032 arch;
  unsigned chipset = riva_draw_chipset (tc, &arch);
  unsigned start;
  char note[160];

  riva_fake_open (&f, arch, chipset);
  riva_draw_straps (tc, &f);
  riva_fake_setup (&f);
  chip = &f.par.riva;
  start = (unsigned) hegel_draw_u64 (tc, 0, (uint64_t) chip->RamAmountKBytes * 1024 - 1);
  snprintf (note, sizeof note, "%s VRAM %u KB start 0x%x", riva_arch_name (arch),
            chip->RamAmountKBytes, start);
  hegel_note (tc, note);

  if (arch == NV_ARCH_03) {
    int h = f.par.SecondCRTC ? 1 : 0;
    u8 cr19 = (u8) hegel_draw_int (tc, 0, 255), cr2d = (u8) hegel_draw_int (tc, 0, 255);
    unsigned dec;
    riva_vga.crtc[h][0x19] = cr19;
    riva_vga.crtc[h][0x2D] = cr2d;
    riva_vga.attr_n = 0;
    chip->SetStartAddress (chip, start);
    dec = riva_vga.crtc[h][0x0D] | (riva_vga.crtc[h][0x0C] << 8)
          | ((riva_vga.crtc[h][0x19] & 0x1F) << 16) | ((riva_vga.crtc[h][0x2D] & 0x60) << 16);
    HEGEL_ASSERT (dec == start >> 2, "CRTC decodes to 0x%x, start >> 2 is 0x%x", dec, start >> 2);
    HEGEL_ASSERT ((riva_vga.crtc[h][0x19] & ~0x1F & 0xFF) == (cr19 & ~0x1F & 0xFF),
                  "CR19 high bits 0x%02x -> 0x%02x", cr19, riva_vga.crtc[h][0x19]);
    HEGEL_ASSERT ((riva_vga.crtc[h][0x2D] & ~0x60 & 0xFF) == (cr2d & ~0x60 & 0xFF),
                  "CR2D other bits 0x%02x -> 0x%02x", cr2d, riva_vga.crtc[h][0x2D]);
    HEGEL_ASSERT (h == 0, "NV3 has one head");
    HEGEL_ASSERT (riva_vga.attr_n >= 2 && riva_vga.attr_log[riva_vga.attr_n - 2] == 0x13
                  && riva_vga.attr_log[riva_vga.attr_n - 1] == ((start & 3) << 1),
                  "pixel pan not programmed (%d attribute writes)", riva_vga.attr_n);
  } else {
    chip->SetStartAddress (chip, start);
    HEGEL_ASSERT (chip->PCRTC[0x800 / 4] == start, "PCRTC 0x800 = 0x%x, start 0x%x",
                  chip->PCRTC[0x800 / 4], start);
  }
  riva_fake_close (&f);
}

static void test_show_hide_cursor (hegel_testcase *tc)
{
  struct riva_fake f;
  RIVA_HW_INST *chip;
  RIVA_HW_STATE st;
  U032 arch;
  unsigned chipset = riva_draw_chipset (tc, &arch);
  int h, i, n;

  riva_fake_open (&f, arch, chipset);
  riva_draw_straps (tc, &f);
  riva_fake_setup (&f);
  chip = &f.par.riva;
  h = f.par.SecondCRTC ? 1 : 0;
  memset (&st, 0, sizeof st);
  st.cursor1 = (U032) hegel_draw_int (tc, 0, 255);
  chip->CurrentState = &st;
  n = hegel_draw_int (tc, 1, 8);
  for (i = 0; i < n; i++) {
    U032 before = st.cursor1;
    int show = hegel_draw_int (tc, INT_MIN, INT_MAX);
    int prev = chip->ShowHideCursor (chip, show);
    HEGEL_ASSERT (prev == (int) (before & 1), "returned %d, cursor was %u", prev, before & 1);
    HEGEL_ASSERT ((st.cursor1 & 1) == (U032) (show & 1), "cursor1 bit 0 %u after show %d",
                  st.cursor1 & 1, show);
    HEGEL_ASSERT ((st.cursor1 & ~1u) == (before & ~1u), "cursor1 other bits changed");
    HEGEL_ASSERT (riva_vga.crtc[h][0x31] == (u8) st.cursor1, "CR31 0x%02x, cursor1 0x%02x",
                  riva_vga.crtc[h][0x31], st.cursor1);
  }
  riva_fake_close (&f);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_start_address, 1000);
  rc |= hegel_run_test_result_n (test_show_hide_cursor, 500);
  return rc;
}
