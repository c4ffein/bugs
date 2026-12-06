/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* VIDIOC_TRY_FMT on both queues (visl_try_fmt_vid_out / _vid_cap), for
** any request userspace can make.  Properties (VIDIOC_TRY_FMT's contract:
** return a format the driver would accept, and be idempotent on it):
** OUTPUT
**  - pixelformat is one of visl_coded_fmts (unknown -> the first one);
**  - width / height lie within that format's frmsize (as enumerated by
**    VIDIOC_ENUM_FRAMESIZES), field NONE, one plane;
**  - sizeimage is nonzero (a zero request becomes max(256 KiB, w*h*3));
** CAPTURE (after S_FMT of a drawn OUTPUT format)
**  - pixelformat is one of the current coded format's decoded formats;
**  - width / height within the coded format's frmsize, field NONE,
**    1 <= num_planes <= VIDEO_MAX_PLANES, every plane's sizeimage nonzero;
** both
**  - trying the result again changes nothing.
** Expected green. */
#include "visl_video_harness.h"

static void same_format (const struct v4l2_format * a, const struct v4l2_format * b,
                         const char * q)
{
  const struct v4l2_pix_format_mplane * x = &a->fmt.pix_mp, * y = &b->fmt.pix_mp;
  unsigned i;
  HEGEL_ASSERT (x->pixelformat == y->pixelformat && x->width == y->width
                && x->height == y->height && x->field == y->field
                && x->num_planes == y->num_planes,
                "%s: TRY_FMT not idempotent: %ux%u fmt %08x planes %u -> %ux%u fmt %08x planes %u",
                q, x->width, x->height, x->pixelformat, x->num_planes,
                y->width, y->height, y->pixelformat, y->num_planes);
  for (i = 0; i < x->num_planes && i < VIDEO_MAX_PLANES; i++)
    HEGEL_ASSERT (x->plane_fmt[i].sizeimage == y->plane_fmt[i].sizeimage,
                  "%s: plane %u sizeimage %u -> %u", q, i, x->plane_fmt[i].sizeimage,
                  y->plane_fmt[i].sizeimage);
}

static void test_try_fmt (hegel_testcase * tc)
{
  struct vv_env e;
  struct v4l2_format f, g;
  struct v4l2_pix_format_mplane * p = &f.fmt.pix_mp;
  const struct visl_coded_format_desc * d;
  u32 req_size;
  unsigned i;
  int ret;

  vh_reset_shim ();
  memset (&e, 0, sizeof e);
  HEGEL_ASSERT (vv_open (tc, &e) == 0, "default format failed");

  /* OUTPUT */
  vv_draw_format (tc, &f, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE);
  req_size = p->plane_fmt[0].sizeimage;
  ret = visl_try_fmt_vid_out (&e.file, NULL, &f);
  HEGEL_ASSERT (ret == 0, "try_fmt_vid_out returned %d", ret);
  d = vv_desc (p->pixelformat);
  HEGEL_ASSERT (d != NULL, "OUTPUT pixelformat %08x is not a coded format", p->pixelformat);
  HEGEL_ASSERT (p->width >= d->frmsize.min_width && p->width <= d->frmsize.max_width
                && p->height >= d->frmsize.min_height && p->height <= d->frmsize.max_height,
                "OUTPUT %ux%u outside %u..%u x %u..%u", p->width, p->height,
                d->frmsize.min_width, d->frmsize.max_width,
                d->frmsize.min_height, d->frmsize.max_height);
  HEGEL_ASSERT (p->field == V4L2_FIELD_NONE && p->num_planes == 1,
                "OUTPUT field %u planes %u", p->field, p->num_planes);
  HEGEL_ASSERT (p->plane_fmt[0].sizeimage != 0, "OUTPUT sizeimage 0");
  if (req_size == 0)
    HEGEL_ASSERT (p->plane_fmt[0].sizeimage >= MIN_CODED_SZ
                  && p->plane_fmt[0].sizeimage >= p->width * p->height * 3,
                  "OUTPUT sizeimage %u for %ux%u", p->plane_fmt[0].sizeimage, p->width,
                  p->height);
  g = f;
  visl_try_fmt_vid_out (&e.file, NULL, &g);
  same_format (&f, &g, "OUTPUT");

  /* Make it current, then CAPTURE. */
  ret = visl_s_fmt_vid_out (&e.file, NULL, &f);
  HEGEL_ASSERT (ret == 0, "s_fmt_vid_out of a tried format returned %d", ret);
  d = e.ctx->coded_format_desc;
  vv_draw_format (tc, &f, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
  ret = visl_try_fmt_vid_cap (&e.file, NULL, &f);
  HEGEL_ASSERT (ret == 0, "try_fmt_vid_cap returned %d", ret);
  {
    int ok = 0;
    for (i = 0; i < d->num_decoded_fmts; i++)
      ok |= d->decoded_fmts[i] == p->pixelformat;
    HEGEL_ASSERT (ok, "CAPTURE pixelformat %08x not a decoded format of %08x",
                  p->pixelformat, d->pixelformat);
  }
  HEGEL_ASSERT (p->width >= d->frmsize.min_width && p->width <= d->frmsize.max_width
                && p->height >= d->frmsize.min_height && p->height <= d->frmsize.max_height,
                "CAPTURE %ux%u outside the coded frmsize", p->width, p->height);
  HEGEL_ASSERT (p->field == V4L2_FIELD_NONE, "CAPTURE field %u", p->field);
  HEGEL_ASSERT (p->num_planes >= 1 && p->num_planes <= VIDEO_MAX_PLANES,
                "CAPTURE num_planes %u", p->num_planes);
  for (i = 0; i < p->num_planes; i++)
    HEGEL_ASSERT (p->plane_fmt[i].sizeimage != 0, "CAPTURE plane %u sizeimage 0", i);
  g = f;
  visl_try_fmt_vid_cap (&e.file, NULL, &g);
  same_format (&f, &g, "CAPTURE");
}

int main (void)
{
  hegel_run_test_n (test_try_fmt, 1000);
  return 0;
}
