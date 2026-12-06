/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* vb2 queue_setup / buf_prepare contract for the four IO nodes (core-io.c:
** risp_io_queue_setup, risp_io_input_queue_setup, risp_io_buffer_prepare).
**
** vb2 calls queue_setup two ways.  REQBUFS: *num_planes == 0, the driver
** fills the plane count and sizes from the current format.  CREATE_BUFS:
** *num_planes != 0 and sizes[] holds the caller's sizes (entries past
** *num_planes zero, as vb2_create_bufs leaves them; 1 plane for META).
** Properties:
**  - REQBUFS reports exactly the format's planes and sizeimages;
**  - CREATE_BUFS succeeds iff the plane count matches the format and every
**    size covers its plane's sizeimage;
**  - a buffer allocated with accepted sizes passes buf_prepare and gets a
**    payload equal to the format's sizeimage per plane; a buffer with one
**    plane too small is refused. */
#include "risp_harness.h"

static void test_queue_setup (hegel_testcase *tc)
{
  fx_reset_globals ();
  struct rcar_isp_core *core = fx_core_new ();
  unsigned int pad = (unsigned int) HEGEL_DRAW_INT (0, RISP_CORE_NUM_PADS - 1);
  struct rcar_isp_core_io *io = &core->io[pad];
  struct file file = { .vdev = &io->vdev };

  /* A non-default format for the video nodes. */
  if (pad == RISP_CORE_OUTPUT1 || pad == RISP_CORE_INPUT1) {
    struct v4l2_format f = { .type = io->queue.type };
    f.fmt.pix_mp.width = (u32) HEGEL_DRAW_INT (0, 6000);
    f.fmt.pix_mp.height = (u32) HEGEL_DRAW_INT (0, 5000);
    if (pad == RISP_CORE_OUTPUT1) {
      f.fmt.pix_mp.pixelformat = HEGEL_DRAW_BOOL () ? V4L2_PIX_FMT_NV16M : V4L2_PIX_FMT_XBGR32;
      HEGEL_ASSERT (risp_io_capture_s_fmt (&file, NULL, &f) == 0, "capture s_fmt");
    } else {
      f.fmt.pix_mp.pixelformat = risp_io_input_formats[HEGEL_DRAW_INT (0, 11)].fourcc;
      HEGEL_ASSERT (risp_io_input_s_fmt (&file, NULL, &f) == 0, "input s_fmt");
    }
  }
  bool mp = V4L2_TYPE_IS_MULTIPLANAR (io->queue.type);
  unsigned int want_planes = mp ? io->format.fmt.pix_mp.num_planes : 1;
  unsigned int want[VB2_MAX_PLANES] = { 0 };
  for (unsigned int i = 0; i < want_planes; i++)
    want[i] = mp ? io->format.fmt.pix_mp.plane_fmt[i].sizeimage : io->format.fmt.meta.buffersize;

  /* REQBUFS. */
  unsigned int nbuf = 4, nplanes = 0, sizes[VB2_MAX_PLANES] = { 0 };
  struct device *alloc[VB2_MAX_PLANES] = { 0 };
  int ret = io->queue.ops->queue_setup (&io->queue, &nbuf, &nplanes, sizes, alloc);
  HEGEL_ASSERT (ret == 0, "REQBUFS queue_setup failed: %d", ret);
  HEGEL_ASSERT (nplanes == want_planes, "planes %u != %u", nplanes, want_planes);
  for (unsigned int i = 0; i < want_planes; i++)
    HEGEL_ASSERT (sizes[i] == want[i], "plane %u size %u != %u", i, sizes[i], want[i]);
  if (pad == RISP_CORE_INPUT1)
    HEGEL_ASSERT (alloc[0] == &fx_vspx_dev, "input buffers not allocated on the VSP-X");

  /* CREATE_BUFS. */
  unsigned int req_planes = mp ? (unsigned int) HEGEL_DRAW_INT (1, VB2_MAX_PLANES) : 1;
  unsigned int req[VB2_MAX_PLANES] = { 0 };
  bool all_big = true;
  for (unsigned int i = 0; i < req_planes; i++) {
    unsigned int w = i < want_planes ? want[i] : 4096;
    switch (HEGEL_DRAW_INT (0, 2)) {
    case 0: req[i] = w; break;
    case 1: req[i] = w + (unsigned int) HEGEL_DRAW_INT (1, 1 << 20); break;
    default: req[i] = (unsigned int) HEGEL_DRAW_INT (0, (int) (w > 0 ? w - 1 : 0)); break;
    }
    if (i < want_planes && req[i] < want[i])
      all_big = false;
  }
  char note[96];
  snprintf (note, sizeof (note), "pad=%u want_planes=%u req_planes=%u", pad, want_planes,
            req_planes);
  hegel_note (tc, note);
  unsigned int np = req_planes, sz[VB2_MAX_PLANES];
  memcpy (sz, req, sizeof (sz));
  ret = io->queue.ops->queue_setup (&io->queue, &nbuf, &np, sz, alloc);
  bool expect_ok = req_planes == want_planes && all_big;
  HEGEL_ASSERT ((ret == 0) == expect_ok, "CREATE_BUFS planes=%u (format %u) all_big=%d: ret %d",
                req_planes, want_planes, all_big, ret);
  if (ret != 0)
    return;

  /* buf_prepare on a buffer of the accepted sizes. */
  struct risp_buffer *b = fx_buf_new (core, pad);
  b->vb.vb2_buf.num_planes = np;
  for (unsigned int i = 0; i < np; i++)
    b->vb.vb2_buf.planes[i].length = sz[i];
  if (pad == RISP_CORE_PARAMS)
    return;   /* params buf_prepare is test_params_job_limits' subject */
  ret = fx_buf_prepare (b);
  HEGEL_ASSERT (ret == 0, "buf_prepare refused a buffer queue_setup accepted: %d", ret);
  for (unsigned int i = 0; i < want_planes; i++)
    HEGEL_ASSERT (b->vb.vb2_buf.planes[i].bytesused == want[i], "plane %u payload", i);

  /* One plane shrunk below sizeimage is refused. */
  unsigned int k = (unsigned int) HEGEL_DRAW_INT (0, (int) want_planes - 1);
  b->vb.vb2_buf.planes[k].length = want[k] - 1;
  HEGEL_ASSERT (fx_buf_prepare (b) == -EINVAL, "short plane %u accepted", k);
}

int main (void)
{
  hegel_run_test_n (test_queue_setup, 1000);
  return 0;
}
