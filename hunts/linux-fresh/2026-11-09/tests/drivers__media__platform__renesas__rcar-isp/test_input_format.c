/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Input (RAW Bayer, OUTPUT_MPLANE) node format negotiation in core-io.c:
** risp_io_input_try_fmt / _s_fmt / _g_fmt / _enum_fmt / _enum_framesizes.
**
** Properties for any requested v4l2_pix_format_mplane:
**  - TRY_FMT result is inside the advertised stepwise range: 128..5120 x
**    128..4096, both multiples of 4 (the step enum_framesizes reports);
**  - the pixel format is one enum_fmt lists; a listed one is kept;
**  - bytesperline = width * bpp (1 for 8-bit, 2 for 10/12-bit), sizeimage =
**    bytesperline * height, one plane, field NONE, colorspace RAW;
**  - an in-range, aligned request keeps its size; out of range clamps;
**  - TRY_FMT is idempotent, and S_FMT then G_FMT returns the TRY_FMT result;
**  - S_FMT on a busy queue fails with -EBUSY and leaves the format alone;
**  - enum_framesizes accepts exactly the enumerated formats. */
#include "risp_harness.h"

static const u32 fx_other_fourcc[] = {
  V4L2_PIX_FMT_XBGR32, V4L2_PIX_FMT_NV16M, V4L2_PIX_FMT_GREY, V4L2_PIX_FMT_Y10, 0,
};

static unsigned int bpp_of (u32 fourcc)
{
  for (unsigned int i = 0; i < ARRAY_SIZE (risp_io_input_formats); i++)
    if (risp_io_input_formats[i].fourcc == fourcc)
      return risp_io_input_formats[i].bpp;
  return 0;
}

static u32 draw_dim (hegel_testcase *tc, u32 lo, u32 hi)
{
  switch (HEGEL_DRAW_INT (0, 3)) {
  case 0: return (u32) HEGEL_DRAW_INT ((int) lo, (int) hi);
  case 1: return (u32) HEGEL_DRAW_INT ((int) lo / 4, (int) hi / 4) * 4;
  case 2: return (u32) HEGEL_DRAW_INT (0, 16384);
  default: return (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  }
}

static void test_input_format (hegel_testcase *tc)
{
  fx_reset_globals ();
  struct rcar_isp_core *core = fx_core_new ();
  struct rcar_isp_core_io *io = &core->io[RISP_CORE_INPUT1];
  struct file file = { .vdev = &io->vdev };

  struct v4l2_format f;
  memset (&f, 0, sizeof (f));
  f.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
  struct v4l2_pix_format_mplane *pix = &f.fmt.pix_mp;
  u32 req_w = draw_dim (tc, RISP_MIN_WIDTH, RISP_MAX_WIDTH);
  u32 req_h = draw_dim (tc, RISP_MIN_HEIGHT, RISP_MAX_HEIGHT);
  pix->width = req_w;
  pix->height = req_h;
  u32 req_fourcc;
  if (HEGEL_DRAW_BOOL ())
    req_fourcc = risp_io_input_formats[HEGEL_DRAW_INT (0,
                     (int) ARRAY_SIZE (risp_io_input_formats) - 1)].fourcc;
  else
    req_fourcc = fx_other_fourcc[HEGEL_DRAW_INT (0, (int) ARRAY_SIZE (fx_other_fourcc) - 1)];
  pix->pixelformat = req_fourcc;
  pix->num_planes = (u8) HEGEL_DRAW_INT (0, 8);
  pix->plane_fmt[0].bytesperline = (u32) HEGEL_DRAW_INT (0, 100000);

  char note[128];
  snprintf (note, sizeof (note), "request %ux%u fourcc=0x%08x", req_w, req_h, req_fourcc);
  hegel_note (tc, note);

  HEGEL_ASSERT (risp_io_input_try_fmt (&file, NULL, &f) == 0, "try_fmt failed");
  unsigned int bpp = bpp_of (pix->pixelformat);
  HEGEL_ASSERT (bpp != 0, "try_fmt produced unlisted fourcc 0x%08x", pix->pixelformat);
  if (bpp_of (req_fourcc))
    HEGEL_ASSERT (pix->pixelformat == req_fourcc, "supported fourcc changed");
  HEGEL_ASSERT (pix->width >= RISP_MIN_WIDTH && pix->width <= RISP_MAX_WIDTH,
                "width %u out of range", pix->width);
  HEGEL_ASSERT (pix->height >= RISP_MIN_HEIGHT && pix->height <= RISP_MAX_HEIGHT,
                "height %u out of range", pix->height);
  HEGEL_ASSERT (pix->width % 4 == 0 && pix->height % 4 == 0, "size %ux%u not 4-aligned",
                pix->width, pix->height);
  if (req_w >= RISP_MIN_WIDTH && req_w <= RISP_MAX_WIDTH && req_w % 4 == 0)
    HEGEL_ASSERT (pix->width == req_w, "aligned in-range width %u became %u", req_w, pix->width);
  if (req_h >= RISP_MIN_HEIGHT && req_h <= RISP_MAX_HEIGHT && req_h % 4 == 0)
    HEGEL_ASSERT (pix->height == req_h, "aligned in-range height %u became %u", req_h,
                  pix->height);
  if (req_w > RISP_MAX_WIDTH)
    HEGEL_ASSERT (pix->width == RISP_MAX_WIDTH, "oversize width %u -> %u", req_w, pix->width);
  if (req_w < RISP_MIN_WIDTH)
    HEGEL_ASSERT (pix->width == RISP_MIN_WIDTH, "undersize width %u -> %u", req_w, pix->width);
  HEGEL_ASSERT (pix->num_planes == 1, "num_planes %u", pix->num_planes);
  HEGEL_ASSERT (pix->plane_fmt[0].bytesperline == pix->width * bpp, "bpl %u for %ux%u bpp",
                pix->plane_fmt[0].bytesperline, pix->width, bpp);
  HEGEL_ASSERT (pix->plane_fmt[0].sizeimage == pix->plane_fmt[0].bytesperline * pix->height,
                "sizeimage %u", pix->plane_fmt[0].sizeimage);
  HEGEL_ASSERT (pix->field == V4L2_FIELD_NONE && pix->colorspace == V4L2_COLORSPACE_RAW,
                "field/colorspace not fixed");

  /* Idempotent. */
  struct v4l2_format f2 = f;
  risp_io_input_try_fmt (&file, NULL, &f2);
  HEGEL_ASSERT (memcmp (&f2.fmt.pix_mp, pix, sizeof (*pix)) == 0, "try_fmt not idempotent");

  /* S_FMT on a busy queue. */
  struct v4l2_format before = { .type = f.type };
  risp_io_input_g_fmt (&file, NULL, &before);
  io->queue.busy = 1;
  struct v4l2_format f3 = { .type = f.type };
  f3.fmt.pix_mp.width = req_w; f3.fmt.pix_mp.height = req_h; f3.fmt.pix_mp.pixelformat = req_fourcc;
  HEGEL_ASSERT (risp_io_input_s_fmt (&file, NULL, &f3) == -EBUSY, "s_fmt on busy queue");
  struct v4l2_format after = { .type = f.type };
  risp_io_input_g_fmt (&file, NULL, &after);
  HEGEL_ASSERT (memcmp (&after.fmt.pix_mp, &before.fmt.pix_mp, sizeof (*pix)) == 0,
                "busy s_fmt changed the format");
  io->queue.busy = 0;

  /* S_FMT then G_FMT == TRY_FMT result. */
  struct v4l2_format f4 = { .type = f.type };
  f4.fmt.pix_mp.width = req_w; f4.fmt.pix_mp.height = req_h; f4.fmt.pix_mp.pixelformat = req_fourcc;
  HEGEL_ASSERT (risp_io_input_s_fmt (&file, NULL, &f4) == 0, "s_fmt failed");
  struct v4l2_format g = { .type = f.type };
  HEGEL_ASSERT (risp_io_input_g_fmt (&file, NULL, &g) == 0, "g_fmt failed");
  HEGEL_ASSERT (g.fmt.pix_mp.width == pix->width && g.fmt.pix_mp.height == pix->height &&
                g.fmt.pix_mp.pixelformat == pix->pixelformat &&
                g.fmt.pix_mp.plane_fmt[0].sizeimage == pix->plane_fmt[0].sizeimage,
                "g_fmt after s_fmt differs from try_fmt");
  /* Wrong buffer type is refused. */
  struct v4l2_format bad = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE };
  HEGEL_ASSERT (risp_io_input_g_fmt (&file, NULL, &bad) == -EINVAL, "g_fmt wrong type");
}

/* enum_fmt and enum_framesizes agree with each other and with try_fmt. */
static void test_input_enum (hegel_testcase *tc)
{
  fx_reset_globals ();
  struct rcar_isp_core *core = fx_core_new ();
  struct rcar_isp_core_io *io = &core->io[RISP_CORE_INPUT1];
  struct file file = { .vdev = &io->vdev };

  u32 index = (u32) HEGEL_DRAW_INT (0, 20);
  struct v4l2_fmtdesc d = { .index = index, .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE };
  int ret = risp_io_input_enum_fmt (&file, NULL, &d);
  if (index >= ARRAY_SIZE (risp_io_input_formats)) {
    HEGEL_ASSERT (ret == -EINVAL, "enum_fmt index %u past the end returned %d", index, ret);
    return;
  }
  HEGEL_ASSERT (ret == 0, "enum_fmt index %u failed", index);
  for (u32 j = 0; j < index; j++) {
    struct v4l2_fmtdesc e = { .index = j };
    risp_io_input_enum_fmt (&file, NULL, &e);
    HEGEL_ASSERT (e.pixelformat != d.pixelformat, "fourcc listed twice (%u, %u)", j, index);
  }
  struct v4l2_frmsizeenum fs = { .index = 0, .pixel_format = d.pixelformat };
  HEGEL_ASSERT (risp_io_input_enum_framesizes (&file, NULL, &fs) == 0, "framesizes refused");
  HEGEL_ASSERT (fs.type == V4L2_FRMSIZE_TYPE_STEPWISE, "not stepwise");
  /* A size drawn on the advertised grid survives try_fmt. */
  u32 w = fs.stepwise.min_width + fs.stepwise.step_width *
          (u32) HEGEL_DRAW_INT (0, (int) ((fs.stepwise.max_width - fs.stepwise.min_width) /
                                          fs.stepwise.step_width));
  u32 h = fs.stepwise.min_height + fs.stepwise.step_height *
          (u32) HEGEL_DRAW_INT (0, (int) ((fs.stepwise.max_height - fs.stepwise.min_height) /
                                          fs.stepwise.step_height));
  struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE };
  f.fmt.pix_mp.width = w; f.fmt.pix_mp.height = h; f.fmt.pix_mp.pixelformat = d.pixelformat;
  risp_io_input_try_fmt (&file, NULL, &f);
  HEGEL_ASSERT (f.fmt.pix_mp.width == w && f.fmt.pix_mp.height == h,
                "advertised size %ux%u became %ux%u", w, h, f.fmt.pix_mp.width,
                f.fmt.pix_mp.height);
  HEGEL_ASSERT (f.fmt.pix_mp.pixelformat == d.pixelformat, "enumerated fourcc not kept");
  struct v4l2_frmsizeenum fs1 = { .index = 1, .pixel_format = d.pixelformat };
  HEGEL_ASSERT (risp_io_input_enum_framesizes (&file, NULL, &fs1) == -EINVAL, "index 1");
  struct v4l2_frmsizeenum fsx = { .index = 0, .pixel_format = V4L2_PIX_FMT_XBGR32 };
  HEGEL_ASSERT (risp_io_input_enum_framesizes (&file, NULL, &fsx) == -EINVAL, "XBGR32 input");
}

int main (void)
{
  int fail = 0;
  fail |= hegel_run_test_result_n (test_input_format, 1000);
  fail |= hegel_run_test_result_n (test_input_enum, 300);
  return fail;
}
