/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_tpg_init's contract: return 0 only with ctx->tpg allocated and set
** up for the CAPTURE format; otherwise return an error.  Checked for every
** CAPTURE pixelformat visl advertises (VIDIOC_ENUM_FMT on the CAPTURE
** queue, with and without V4L2_FMTDESC_FLAG_ENUM_ALL, which adds P010) and
** for arbitrary fourccs.
**
** Suspect (from reading, visl-video.c ~100-131): when tpg_s_fourcc refuses
** the format, ret holds tpg_s_fourcc's bool (false == 0); the err_fourcc
** path frees the TPG and returns that 0.  The TPG (v4l2-tpg-core.c
** tpg_s_fourcc) has no P010 case, so P010, which visl advertises under
** ENUM_ALL, takes that path.  Latent through S_FMT today: try_fmt_vid_cap
** replaces any format outside the coded format's (NV12/YUV420) list.  The
** shim's tpg_s_fourcc accepts NV12 / YUV420 only, as the real one does
** among visl's formats.  Expected red (P010). */
#include "visl_video_harness.h"

static void test_tpg_init (hegel_testcase * tc)
{
  struct vv_env e;
  struct v4l2_fmtdesc fd;
  u32 fourcc;
  int ret;
  char note[64];

  vh_reset_shim ();
  memset (&e, 0, sizeof e);
  HEGEL_ASSERT (vv_open (tc, &e) == 0, "default format failed");

  if (HEGEL_DRAW_BOOL ()) {
    /* An advertised CAPTURE format. */
    memset (&fd, 0, sizeof fd);
    fd.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    fd.index = hegel_draw_int (tc, 0, 2) | (HEGEL_DRAW_BOOL () ? V4L2_FMTDESC_FLAG_ENUM_ALL : 0);
    hegel_assume (tc, visl_enum_fmt_vid_cap (&e.file, NULL, &fd) == 0);
    fourcc = fd.pixelformat;
  } else {
    fourcc = vv_draw_fourcc (tc);
  }
  snprintf (note, sizeof note, "CAPTURE pixelformat %08x", fourcc);
  hegel_note (tc, note);

  e.ctx->decoded_fmt.fmt.pix_mp.pixelformat = fourcc;
  ret = visl_tpg_init (e.ctx);
  if (ret == 0) {
    HEGEL_ASSERT (e.ctx->tpg.alloced,
                  "visl_tpg_init returned 0 for %08x with the TPG freed", fourcc);
    HEGEL_ASSERT (e.ctx->tpg.fourcc == fourcc, "TPG fourcc %08x, asked %08x",
                  e.ctx->tpg.fourcc, fourcc);
  } else {
    HEGEL_ASSERT (ret < 0, "visl_tpg_init returned %d", ret);
  }
}

int main (void)
{
  hegel_run_test_n (test_tpg_init, 500);
  return 0;
}
