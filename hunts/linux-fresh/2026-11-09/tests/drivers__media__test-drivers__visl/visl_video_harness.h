/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/media/test-drivers/visl/visl-video.c: the format
** ioctls, the vb2 queue ops and request validation.  The kernel file is
** #included so its static functions are reachable.  Never include this and
** visl_dec_harness.h in one test (visl-debugfs.h has no include guard).
**
** vv_open() builds a context the way visl_open does: queues initialised by
** visl_queue_init, then visl_set_default_format; a struct file whose
** private data is the v4l2_fh, as visl_file_to_ctx expects. */
#ifndef VISL_VIDEO_HARNESS_H
#define VISL_VIDEO_HARNESS_H

#include "visl-video.c"
#include "visl_globals.h"

/* visl-core.c's control tables: visl-video.c only takes their address. */
const struct visl_ctrls visl_fwht_ctrls;
const struct visl_ctrls visl_mpeg2_ctrls;
const struct visl_ctrls visl_vp8_ctrls;
const struct visl_ctrls visl_vp9_ctrls;
const struct visl_ctrls visl_h264_ctrls;
const struct visl_ctrls visl_hevc_ctrls;
const struct visl_ctrls visl_av1_ctrls;

struct vv_env {
  struct visl_dev *     dev;
  struct visl_ctx *     ctx;
  struct v4l2_m2m_ctx * m2m;
  struct file           file;
};

static int vv_open (hegel_testcase * tc, struct vv_env * e)
{
  e->dev = hegel_alloc (tc, sizeof (*e->dev));
  e->ctx = hegel_alloc (tc, sizeof (*e->ctx));
  e->m2m = hegel_alloc (tc, sizeof (*e->m2m));
  e->ctx->dev = e->dev;
  e->ctx->tpg_str_buf = calloc (1, TPG_STR_BUF_SZ);
  e->ctx->fh.m2m_ctx = e->m2m;
  e->ctx->fh.ctrl_handler = &e->ctx->hdl;
  e->file.private_data = &e->ctx->fh;
  if (visl_queue_init (e->ctx, &e->m2m->out_q_ctx.q, &e->m2m->cap_q_ctx.q) != 0)
    return -1;
  return visl_set_default_format (e->ctx);
}

/* A fourcc: one of visl's coded formats, one of the decoded ones (incl.
** P010, which VIDIOC_ENUM_FMT with V4L2_FMTDESC_FLAG_ENUM_ALL advertises),
** or anything. */
static u32 vv_draw_fourcc (hegel_testcase * tc)
{
  static const u32 known[] = {
    V4L2_PIX_FMT_FWHT_STATELESS, V4L2_PIX_FMT_MPEG2_SLICE, V4L2_PIX_FMT_VP8_FRAME,
    V4L2_PIX_FMT_VP9_FRAME, V4L2_PIX_FMT_H264_SLICE, V4L2_PIX_FMT_HEVC_SLICE,
    V4L2_PIX_FMT_AV1_FRAME, V4L2_PIX_FMT_NV12, V4L2_PIX_FMT_YUV420, V4L2_PIX_FMT_P010,
  };
  if (HEGEL_DRAW_BOOL ())
    return known[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (known) - 1)];
  return (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
}

/* A multiplanar format request as userspace fills it for S/TRY_FMT. */
static void vv_draw_format (hegel_testcase * tc, struct v4l2_format * f, u32 type)
{
  struct v4l2_pix_format_mplane * p = &f->fmt.pix_mp;
  unsigned i;
  memset (f, 0, sizeof (*f));
  f->type = type;
  p->pixelformat = vv_draw_fourcc (tc);
  p->width = HEGEL_DRAW_BOOL () ? hegel_draw_int (tc, 0, 20000) : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  p->height = HEGEL_DRAW_BOOL () ? hegel_draw_int (tc, 0, 20000) : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  p->field = hegel_draw_int (tc, V4L2_FIELD_ANY, V4L2_FIELD_INTERLACED_BT);
  p->num_planes = hegel_draw_int (tc, 0, VIDEO_MAX_PLANES);
  p->colorspace = hegel_draw_int (tc, 0, 12);
  p->ycbcr_enc = hegel_draw_int (tc, 0, 8);
  p->quantization = hegel_draw_int (tc, 0, 2);
  p->xfer_func = hegel_draw_int (tc, 0, 7);
  for (i = 0; i < VIDEO_MAX_PLANES; i++)
    p->plane_fmt[i].sizeimage = HEGEL_DRAW_BOOL () ? 0 : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
}

static const struct visl_coded_format_desc * vv_desc (u32 fourcc)
{
  size_t i;
  for (i = 0; i < num_coded_fmts; i++)
    if (visl_coded_fmts[i].pixelformat == fourcc)
      return &visl_coded_fmts[i];
  return NULL;
}

#endif
