/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_queue_setup, vb2's queue_setup contract (videobuf2-core.h):
**  - *num_planes == 0 (REQBUFS): set *num_planes and sizes[] from the
**    queue's current format, return 0;
**  - *num_planes != 0 (CREATE_BUFS): return 0 iff it equals the format's
**    plane count and every sizes[i] >= that plane's sizeimage, -EINVAL
**    otherwise, and leave the arguments as given.
** The current formats come from a drawn S_FMT on the queue first.
** Expected green. */
#include "visl_video_harness.h"

static void test_queue_setup (hegel_testcase * tc)
{
  struct vv_env e;
  struct v4l2_format f;
  struct vb2_queue * q;
  const struct v4l2_pix_format_mplane * cur;
  unsigned int nbuf, np, sizes[VB2_MAX_PLANES], given[VB2_MAX_PLANES], i;
  int out, ret, want;

  vh_reset_shim ();
  memset (&e, 0, sizeof e);
  HEGEL_ASSERT (vv_open (tc, &e) == 0, "default format failed");
  out = HEGEL_DRAW_BOOL ();
  vv_draw_format (tc, &f, out ? V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE
                              : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
  if (out)
    visl_s_fmt_vid_out (&e.file, NULL, &f);
  else
    visl_s_fmt_vid_cap (&e.file, NULL, &f);
  q = out ? &e.m2m->out_q_ctx.q : &e.m2m->cap_q_ctx.q;
  cur = out ? &e.ctx->coded_fmt.fmt.pix_mp : &e.ctx->decoded_fmt.fmt.pix_mp;

  nbuf = hegel_draw_int (tc, 1, 32);
  np = HEGEL_DRAW_BOOL () ? 0 : hegel_draw_int (tc, 1, VB2_MAX_PLANES);
  for (i = 0; i < VB2_MAX_PLANES; i++) {
    u32 si = i < cur->num_planes ? cur->plane_fmt[i].sizeimage : 0;
    sizes[i] = HEGEL_DRAW_BOOL () ? si + (u32) hegel_draw_int (tc, -1, 1)
                                  : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
    given[i] = sizes[i];
  }

  if (np == 0) {
    ret = visl_queue_setup (q, &nbuf, &np, sizes, NULL);
    HEGEL_ASSERT (ret == 0, "REQBUFS queue_setup returned %d", ret);
    HEGEL_ASSERT (np == cur->num_planes && np >= 1 && np <= VB2_MAX_PLANES,
                  "num_planes %u, format has %u", np, cur->num_planes);
    for (i = 0; i < np; i++)
      HEGEL_ASSERT (sizes[i] == cur->plane_fmt[i].sizeimage, "sizes[%u] %u, sizeimage %u",
                    i, sizes[i], cur->plane_fmt[i].sizeimage);
  } else {
    unsigned np0 = np;
    want = np == cur->num_planes ? 0 : -EINVAL;
    for (i = 0; want == 0 && i < cur->num_planes; i++)
      if (sizes[i] < cur->plane_fmt[i].sizeimage)
        want = -EINVAL;
    ret = visl_queue_setup (q, &nbuf, &np, sizes, NULL);
    HEGEL_ASSERT (ret == want, "CREATE_BUFS queue_setup(%u planes) returned %d, want %d",
                  np0, ret, want);
    HEGEL_ASSERT (np == np0 && memcmp (sizes, given, sizeof sizes) == 0,
                  "CREATE_BUFS queue_setup modified its arguments");
  }
}

int main (void)
{
  hegel_run_test_n (test_queue_setup, 1000);
  return 0;
}
