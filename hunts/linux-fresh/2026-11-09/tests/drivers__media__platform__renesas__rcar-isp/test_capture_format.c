/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Capture (output1, CAPTURE_MPLANE) node: risp_io_capture_try_format() in
** core-io.c and the DMA programming that consumes its result,
** risp_core_config_output() in core.c.
**
** Properties for any requested format:
**  - size inside 128..5120 x 128..4096, multiples of 4;
**  - pixelformat is NV16M or XBGR32 (what enum_fmt lists), a listed one kept;
**  - XBGR32: 1 plane, bytesperline = ALIGN(width * 4, 256); NV16M: 2 planes
**    (Y and interleaved CbCr, 4:2:2 so full height), each bytesperline =
**    ALIGN(width, 256); every bytesperline is a multiple of 256 and at least
**    the bytes one line needs; sizeimage = bytesperline * height;
**  - quantization LIM for NV16M, FULL for XBGR32; idempotent;
**  - risp_core_config_output() accepts the result and programs, for all four
**    frame slots, stride registers equal to the planes' bytesperline, and the
**    flush register's 16-bit EOF padding field holds bytesperline untruncated. */
#include "risp_harness.h"

static void test_capture_format (hegel_testcase *tc)
{
  fx_reset_globals ();
  struct rcar_isp_core *core = fx_core_new ();
  struct rcar_isp_core_io *io = &core->io[RISP_CORE_OUTPUT1];
  struct file file = { .vdev = &io->vdev };

  struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE };
  struct v4l2_pix_format_mplane *pix = &f.fmt.pix_mp;
  u32 req_w = HEGEL_DRAW_BOOL () ? (u32) HEGEL_DRAW_INT (0, 6000)
                                 : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 req_h = HEGEL_DRAW_BOOL () ? (u32) HEGEL_DRAW_INT (0, 5000)
                                 : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  static const u32 fourccs[] = { V4L2_PIX_FMT_NV16M, V4L2_PIX_FMT_XBGR32, V4L2_PIX_FMT_SBGGR8, 0 };
  u32 req_fourcc = fourccs[HEGEL_DRAW_INT (0, (int) ARRAY_SIZE (fourccs) - 1)];
  pix->width = req_w;
  pix->height = req_h;
  pix->pixelformat = req_fourcc;
  pix->num_planes = (u8) HEGEL_DRAW_INT (0, 8);

  char note[128];
  snprintf (note, sizeof (note), "request %ux%u fourcc=0x%08x", req_w, req_h, req_fourcc);
  hegel_note (tc, note);

  HEGEL_ASSERT (risp_io_capture_try_fmt (&file, NULL, &f) == 0, "try_fmt failed");
  HEGEL_ASSERT (pix->width >= RISP_MIN_WIDTH && pix->width <= RISP_MAX_WIDTH &&
                pix->height >= RISP_MIN_HEIGHT && pix->height <= RISP_MAX_HEIGHT,
                "size %ux%u out of range", pix->width, pix->height);
  HEGEL_ASSERT (pix->width % 4 == 0 && pix->height % 4 == 0, "size not aligned");
  HEGEL_ASSERT (pix->pixelformat == V4L2_PIX_FMT_NV16M || pix->pixelformat == V4L2_PIX_FMT_XBGR32,
                "unlisted fourcc 0x%08x", pix->pixelformat);
  if (req_fourcc == V4L2_PIX_FMT_NV16M || req_fourcc == V4L2_PIX_FMT_XBGR32)
    HEGEL_ASSERT (pix->pixelformat == req_fourcc, "listed fourcc changed");

  unsigned int bytes_per_px = pix->pixelformat == V4L2_PIX_FMT_XBGR32 ? 4 : 1;
  unsigned int planes = pix->pixelformat == V4L2_PIX_FMT_NV16M ? 2 : 1;
  HEGEL_ASSERT (pix->num_planes == planes, "num_planes %u, expected %u", pix->num_planes, planes);
  for (unsigned int i = 0; i < planes; i++) {
    u32 bpl = pix->plane_fmt[i].bytesperline;
    HEGEL_ASSERT (bpl % 256 == 0, "plane %u bpl %u not 256-aligned", i, bpl);
    HEGEL_ASSERT (bpl >= pix->width * bytes_per_px, "plane %u bpl %u < line bytes", i, bpl);
    HEGEL_ASSERT (bpl < pix->width * bytes_per_px + 256, "plane %u bpl %u over-padded", i, bpl);
    HEGEL_ASSERT (pix->plane_fmt[i].sizeimage == bpl * pix->height, "plane %u sizeimage", i);
  }
  HEGEL_ASSERT (pix->quantization == (pix->pixelformat == V4L2_PIX_FMT_NV16M
                                      ? V4L2_QUANTIZATION_LIM_RANGE
                                      : V4L2_QUANTIZATION_FULL_RANGE), "quantization");
  struct v4l2_format f2 = f;
  risp_io_capture_try_fmt (&file, NULL, &f2);
  HEGEL_ASSERT (memcmp (&f2.fmt.pix_mp, pix, sizeof (*pix)) == 0, "try_fmt not idempotent");

  /* Program the DMA for this format. */
  int ret = risp_core_config_output (core, 0, pix);
  HEGEL_ASSERT (ret == 0, "config_output refused a try_fmt result: %d", ret);
  for (unsigned int frame = 0; frame < 4; frame++) {
    HEGEL_ASSERT (fx_reg (core, ISPCORE_DMA_IMAGE_FRAME_STRIDE_COMP0 (0, frame)) ==
                  pix->plane_fmt[0].bytesperline, "frame %u stride0", frame);
    if (planes == 2)
      HEGEL_ASSERT (fx_reg (core, ISPCORE_DMA_IMAGE_FRAME_STRIDE_COMP1 (0, frame)) ==
                    pix->plane_fmt[1].bytesperline, "frame %u stride1", frame);
    HEGEL_ASSERT (fx_reg (core, ISPCORE_DMA_IMAGE_FRAME_MODE (0, frame)) == (planes == 2),
                  "frame %u mode", frame);
  }
  u32 flush = fx_reg (core, ISPCORE_DMA_IMAGE_FLUSH_OUT_REG (0));
  HEGEL_ASSERT ((flush >> ISPCORE_DMA_IMAGE_FLUSH_OUT_PADDING_PIXEL_EOF_SHIFT) ==
                pix->plane_fmt[0].bytesperline,
                "flush EOF padding field 0x%x truncates bytesperline %u",
                flush >> 16, pix->plane_fmt[0].bytesperline);
  HEGEL_ASSERT (fx_reg (core, ISPCORE_DMA_IMAGE_AXI_CONFIG_REG (0)) == (BIT (31) | 7), "axi");
}

/* Every format either node lists maps onto the hardware: input fourccs to a
** media bus code and a VSP-X fourcc of the same container width, output
** fourccs to a bus code; nothing listed maps to 0 / -EINVAL. */
static void test_format_maps (hegel_testcase *tc)
{
  fx_reset_globals ();
  struct rcar_isp_core *core = fx_core_new ();
  unsigned int i = (unsigned int) HEGEL_DRAW_INT (0, (int) ARRAY_SIZE (risp_io_input_formats) - 1);
  struct rcar_isp_core_io *in = &core->io[RISP_CORE_INPUT1];
  in->format.fmt.pix_mp.pixelformat = risp_io_input_formats[i].fourcc;
  HEGEL_ASSERT (risp_core_pix2bus (in) != 0, "input fourcc %u has no bus code", i);
  int v = risp_core_pixfmt_to_vspx (risp_io_input_formats[i].fourcc);
  HEGEL_ASSERT (v >= 0, "input fourcc %u has no VSP-X format", i);
  unsigned int vspx_bpp = (u32) v == V4L2_PIX_FMT_GREY ? 1 : 2;
  HEGEL_ASSERT (vspx_bpp == risp_io_input_formats[i].bpp, "fourcc %u bpp %u, VSP-X reads %u", i,
                risp_io_input_formats[i].bpp, vspx_bpp);

  struct rcar_isp_core_io *out = &core->io[RISP_CORE_OUTPUT1];
  struct file file = { .vdev = &out->vdev };
  struct v4l2_fmtdesc d = { .index = (u32) HEGEL_DRAW_INT (0, 1),
                            .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE };
  HEGEL_ASSERT (risp_io_capture_enum_fmt (&file, NULL, &d) == 0, "capture enum_fmt");
  out->format.fmt.pix_mp.pixelformat = d.pixelformat;
  HEGEL_ASSERT (risp_core_pix2bus (out) != 0, "output fourcc has no bus code");
  struct v4l2_pix_format_mplane pix = { .width = 1920, .height = 1080, .pixelformat = d.pixelformat };
  risp_io_capture_try_format (out, &pix);
  HEGEL_ASSERT (risp_core_config_output (core, 0, &pix) == 0, "listed output fourcc refused");
  struct v4l2_frmsizeenum fs = { .pixel_format = d.pixelformat };
  HEGEL_ASSERT (risp_io_capture_enum_framesizes (&file, NULL, &fs) == 0, "framesizes");
}

int main (void)
{
  int fail = 0;
  fail |= hegel_run_test_result_n (test_capture_format, 1000);
  fail |= hegel_run_test_result_n (test_format_maps, 200);
  return fail;
}
