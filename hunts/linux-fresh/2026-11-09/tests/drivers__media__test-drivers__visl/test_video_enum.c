/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Enumeration ioctls agree with what the format ioctls accept.
**  - ENUM_FMT(OUTPUT) index i: 0 and a coded format iff i < 7; TRY_FMT of
**    it keeps the pixelformat; ENUM_FRAMESIZES of it (index 0) is
**    STEPWISE and TRY_FMT's width/height fall inside it; index != 0 or an
**    unknown fourcc is -EINVAL.
**  - ENUM_FMT(CAPTURE) index i (flag ENUM_ALL drawn): -EINVAL iff i is past
**    the list; f->index comes back without the flag; without ENUM_ALL the
**    format is one TRY_FMT(CAPTURE) keeps unchanged.
**  - QUERYCAP names the driver "visl", NUL-terminated within its fields.
** Expected green. */
#include "visl_video_harness.h"

static void test_enum (hegel_testcase * tc)
{
  struct vv_env e;
  struct v4l2_fmtdesc fd;
  struct v4l2_frmsizeenum fs;
  struct v4l2_format f;
  struct v4l2_capability cap;
  u32 idx;
  int ret, all;

  vh_reset_shim ();
  memset (&e, 0, sizeof e);
  HEGEL_ASSERT (vv_open (tc, &e) == 0, "default format failed");

  /* OUTPUT */
  memset (&fd, 0, sizeof fd);
  idx = HEGEL_DRAW_BOOL () ? (u32) hegel_draw_int (tc, 0, 9) : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  fd.index = idx;
  fd.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
  ret = visl_enum_fmt_vid_out (&e.file, NULL, &fd);
  HEGEL_ASSERT ((ret == 0) == (idx < num_coded_fmts), "ENUM_FMT(OUTPUT) %u returned %d", idx, ret);
  if (ret == 0) {
    const struct visl_coded_format_desc * d = vv_desc (fd.pixelformat);
    u32 fsidx = HEGEL_DRAW_BOOL () ? 0 : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
    HEGEL_ASSERT (d != NULL, "enumerated %08x is not a coded format", fd.pixelformat);
    vv_draw_format (tc, &f, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE);
    f.fmt.pix_mp.pixelformat = fd.pixelformat;
    visl_try_fmt_vid_out (&e.file, NULL, &f);
    HEGEL_ASSERT (f.fmt.pix_mp.pixelformat == fd.pixelformat, "TRY_FMT changed %08x to %08x",
                  fd.pixelformat, f.fmt.pix_mp.pixelformat);
    memset (&fs, 0, sizeof fs);
    fs.index = fsidx;
    fs.pixel_format = fd.pixelformat;
    ret = visl_enum_framesizes (&e.file, NULL, &fs);
    HEGEL_ASSERT ((ret == 0) == (fsidx == 0), "ENUM_FRAMESIZES index %u returned %d", fsidx, ret);
    if (ret == 0) {
      HEGEL_ASSERT (fs.type == V4L2_FRMSIZE_TYPE_STEPWISE, "frmsize type %u", fs.type);
      HEGEL_ASSERT (f.fmt.pix_mp.width >= fs.stepwise.min_width
                    && f.fmt.pix_mp.width <= fs.stepwise.max_width
                    && f.fmt.pix_mp.height >= fs.stepwise.min_height
                    && f.fmt.pix_mp.height <= fs.stepwise.max_height,
                    "TRY_FMT %ux%u outside enumerated sizes", f.fmt.pix_mp.width,
                    f.fmt.pix_mp.height);
      HEGEL_ASSERT (fs.stepwise.step_width >= 1 && fs.stepwise.step_height >= 1
                    && fs.stepwise.min_width <= fs.stepwise.max_width
                    && fs.stepwise.min_height <= fs.stepwise.max_height,
                    "malformed stepwise sizes");
    }
  }
  memset (&fs, 0, sizeof fs);
  fs.pixel_format = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  hegel_assume (tc, vv_desc (fs.pixel_format) == NULL);
  HEGEL_ASSERT (visl_enum_framesizes (&e.file, NULL, &fs) == -EINVAL,
                "ENUM_FRAMESIZES accepted unknown fourcc %08x", fs.pixel_format);

  /* CAPTURE */
  memset (&fd, 0, sizeof fd);
  all = HEGEL_DRAW_BOOL ();
  idx = HEGEL_DRAW_BOOL () ? (u32) hegel_draw_int (tc, 0, 4)
                           : (u32) hegel_draw_u64 (tc, 0, V4L2_FMTDESC_FLAG_ENUM_ALL - 1);
  fd.index = idx | (all ? V4L2_FMTDESC_FLAG_ENUM_ALL : 0);
  fd.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
  ret = visl_enum_fmt_vid_cap (&e.file, NULL, &fd);
  {
    u32 n = all ? ARRAY_SIZE (visl_extended_decoded_fmts)
                : e.ctx->coded_format_desc->num_decoded_fmts;
    HEGEL_ASSERT ((ret == 0) == (idx < n), "ENUM_FMT(CAPTURE) %u (all %d) returned %d",
                  idx, all, ret);
    HEGEL_ASSERT (fd.index == idx, "index came back as %08x", fd.index);
  }
  if (ret == 0 && !all) {
    vv_draw_format (tc, &f, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
    f.fmt.pix_mp.pixelformat = fd.pixelformat;
    visl_try_fmt_vid_cap (&e.file, NULL, &f);
    HEGEL_ASSERT (f.fmt.pix_mp.pixelformat == fd.pixelformat,
                  "TRY_FMT(CAPTURE) changed enumerated %08x to %08x", fd.pixelformat,
                  f.fmt.pix_mp.pixelformat);
  }

  /* QUERYCAP */
  memset (&cap, 0xff, sizeof cap);
  visl_querycap (&e.file, NULL, &cap);
  HEGEL_ASSERT (strnlen ((char *) cap.driver, sizeof cap.driver) < sizeof cap.driver
                && strcmp ((char *) cap.driver, "visl") == 0, "driver name");
  HEGEL_ASSERT (strnlen ((char *) cap.card, sizeof cap.card) < sizeof cap.card
                && strnlen ((char *) cap.bus_info, sizeof cap.bus_info) < sizeof cap.bus_info,
                "card / bus_info not terminated");
}

int main (void)
{
  hegel_run_test_n (test_enum, 1000);
  return 0;
}
