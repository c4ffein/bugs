/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* vb2 buffer ops of visl after a drawn S_FMT on each queue:
**  - buf_prepare: -EINVAL iff plane 0 is smaller than the queue's current
**    plane-0 sizeimage, else 0; on CAPTURE the payload of plane 0 becomes
**    that sizeimage.  visl reads the size through the single-planar view
**    (fmt.pix.sizeimage) of a multiplanar format; the property is stated
**    on the multiplanar field (fmt.pix_mp.plane_fmt[0].sizeimage), which is
**    what userspace set and what queue_setup used.
**  - buf_out_validate sets the OUTPUT buffer's field to NONE.
**  - start_streaming resets the queue's sequence, records the CAPTURE
**    streamon time, returns 0; stop_streaming completes without error.
** Expected green. */
#include "visl_video_harness.h"

static void test_buf_prepare (hegel_testcase * tc)
{
  struct vv_env e;
  struct v4l2_format f;
  struct v4l2_m2m_buffer * mb;
  struct vb2_buffer * vb;
  struct vb2_queue * q;
  u32 si;
  int out, ret;

  vh_reset_shim ();
  memset (&e, 0, sizeof e);
  HEGEL_ASSERT (vv_open (tc, &e) == 0, "default format failed");
  vv_draw_format (tc, &f, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE);
  HEGEL_ASSERT (visl_s_fmt_vid_out (&e.file, NULL, &f) == 0, "S_FMT(OUTPUT)");
  vv_draw_format (tc, &f, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
  HEGEL_ASSERT (visl_s_fmt_vid_cap (&e.file, NULL, &f) == 0, "S_FMT(CAPTURE)");

  out = HEGEL_DRAW_BOOL ();
  q = out ? &e.m2m->out_q_ctx.q : &e.m2m->cap_q_ctx.q;
  si = out ? e.ctx->coded_fmt.fmt.pix_mp.plane_fmt[0].sizeimage
           : e.ctx->decoded_fmt.fmt.pix_mp.plane_fmt[0].sizeimage;

  mb = hegel_alloc (tc, sizeof (*mb));
  vb = &mb->vb.vb2_buf;
  vb->vb2_queue = q;
  vb->type = q->type;
  vb->num_planes = 1;
  vb->planes[0].length = HEGEL_DRAW_BOOL () ? si + (u32) hegel_draw_int (tc, -1, 1)
                                            : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  vb->planes[0].bytesused = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);

  ret = visl_buf_prepare (vb);
  HEGEL_ASSERT (ret == (vb->planes[0].length < si ? -EINVAL : 0),
                "%s buf_prepare: plane %u, sizeimage %u, returned %d",
                out ? "OUTPUT" : "CAPTURE", vb->planes[0].length, si, ret);
  if (!out)
    HEGEL_ASSERT (vb->planes[0].bytesused == si, "CAPTURE payload %u, sizeimage %u",
                  vb->planes[0].bytesused, si);

  if (out) {
    mb->vb.field = hegel_draw_int (tc, 0, 9);
    HEGEL_ASSERT (visl_buf_out_validate (vb) == 0 && mb->vb.field == V4L2_FIELD_NONE,
                  "buf_out_validate left field %u", mb->vb.field);
  }

  e.ctx->q_data[out ? V4L2_M2M_SRC : V4L2_M2M_DST].sequence = hegel_draw_int (tc, 0, 1000);
  kshim_jiffies = hegel_draw_u64 (tc, 0, INT64_MAX);
  ret = visl_start_streaming (q, hegel_draw_int (tc, 0, 32));
  HEGEL_ASSERT (ret == 0, "start_streaming returned %d", ret);
  HEGEL_ASSERT (e.ctx->q_data[out ? V4L2_M2M_SRC : V4L2_M2M_DST].sequence == 0,
                "sequence not reset");
  if (!out)
    HEGEL_ASSERT (e.ctx->capture_streamon_jiffies == kshim_jiffies, "streamon time not kept");
  visl_stop_streaming (q);
}

int main (void)
{
  hegel_run_test_n (test_buf_prepare, 1000);
  return 0;
}
