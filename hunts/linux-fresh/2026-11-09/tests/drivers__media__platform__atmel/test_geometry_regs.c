/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* configure_geometry (drivers/media/platform/atmel/atmel-isi.c) after a
** successful VIDIOC_S_FMT, with a sensor whose sizes stay within the ISI's
** advertised 2048x2048, the registers captured from the MMIO window.
**
** Properties: the programmed geometry describes the negotiated format,
** since sizeimage (what userspace buffers are sized for) is computed from
** it:
**  - CFG2: IM_HSIZE + 1 == width, IM_VSIZE + 1 == height, and the bits
**    outside the size fields are exactly the format's swap/grayscale bits;
**  - preview path enabled iff the fourcc is RGB565 / RGB32 / Y16;
**  - on the preview path, PSIZE: PREV_HSIZE + 1 == width and
**    PREV_VSIZE + 1 == height (the path that actually writes the buffer);
**  - PDECF is "no sampling" (16).
**
** Suspect: ISI_PSIZE_PREV_{H,V}SIZE_MASK are 10 bits (max 1024) while
** isi_try_fmt allows up to 2048 for every format, so RGB565 / Y16 above
** 1024 pixels programs a truncated preview size while sizeimage covers
** the full frame.  The PSIZE assert is on its own line. */
#include "isi_harness.h"

#define REG(off) h_regs[(off) / 4]

static void test_geometry (hegel_testcase *tc)
{
  h_reset (tc);
  h_draw_sensor (tc, false, 2048);
  int cret;
  struct atmel_isi *isi = h_probe (&cret);
  HEGEL_ASSERT (cret == 0, "notify_complete failed: %d", cret);

  struct v4l2_format f;
  memset (&f, 0, sizeof f);
  f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  f.fmt.pix.pixelformat =
    isi->user_formats[hegel_draw_int (tc, 0, (int) isi->num_user_formats - 1)]->fourcc;
  f.fmt.pix.width = (u32) hegel_draw_int (tc, 1, 2048);
  f.fmt.pix.height = (u32) hegel_draw_int (tc, 1, 2048);

  struct file file = { isi };
  int ret = isi_s_fmt_vid_cap (&file, NULL, &f);
  HEGEL_ASSERT (ret == 0, "S_FMT failed: %d", ret);

  u32 w = isi->fmt.fmt.pix.width, h = isi->fmt.fmt.pix.height;
  char note[128];
  snprintf (note, sizeof note, "format %.4s %ux%u", (char *) &isi->current_fmt->fourcc, w, h);
  hegel_note (tc, note);
  HEGEL_ASSERT (w >= 1 && w <= 2048 && h >= 1 && h <= 2048, "sensor out of its range");

  memset (h_regs, 0, sizeof h_regs);
  configure_geometry (isi);

  u32 cfg2 = REG (ISI_CFG2), psize = REG (ISI_PSIZE);
  u32 hs = (cfg2 & ISI_CFG2_IM_HSIZE_MASK) >> ISI_CFG2_IM_HSIZE_OFFSET;
  u32 vs = (cfg2 & ISI_CFG2_IM_VSIZE_MASK) >> ISI_CFG2_IM_VSIZE_OFFSET;
  HEGEL_ASSERT (hs + 1 == w && vs + 1 == h, "CFG2 size %ux%u for format %ux%u", hs + 1, vs + 1,
                w, h);
  HEGEL_ASSERT ((cfg2 & ~(ISI_CFG2_IM_HSIZE_MASK | ISI_CFG2_IM_VSIZE_MASK))
                  == isi->current_fmt->swap,
                "CFG2 control bits 0x%x, expected swap 0x%x", cfg2, isi->current_fmt->swap);
  HEGEL_ASSERT (isi->enable_preview_path == h_is_preview_fourcc (isi->current_fmt->fourcc),
                "preview path %d for this fourcc", isi->enable_preview_path);
  HEGEL_ASSERT (REG (ISI_PDECF) == ISI_PDECF_NO_SAMPLING, "PDECF 0x%x", REG (ISI_PDECF));
  if (isi->enable_preview_path) {
    u32 phs = (psize & ISI_PSIZE_PREV_HSIZE_MASK) >> ISI_PSIZE_PREV_HSIZE_OFFSET;
    u32 pvs = (psize & ISI_PSIZE_PREV_VSIZE_MASK) >> ISI_PSIZE_PREV_VSIZE_OFFSET;
    HEGEL_ASSERT (phs + 1 == w && pvs + 1 == h,
                  "preview PSIZE %ux%u programmed for a %ux%u format (sizeimage %u)", phs + 1,
                  pvs + 1, w, h, isi->fmt.fmt.pix.sizeimage);
  }
}

int main (void)
{
  hegel_run_test_n (test_geometry, 1000);
  return 0;
}
