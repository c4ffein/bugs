/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* S_FMT sequences on both queues and the test pattern generator.  visl
** draws every decoded frame with ctx->tpg (visl_tpg_fill), so after any
** S_FMT that reports success the TPG must be allocated and set to the
** CAPTURE pixelformat.  Model-checked after every call of a drawn sequence
** of VIDIOC_S_FMT(OUTPUT) / VIDIOC_S_FMT(CAPTURE) with drawn requests:
**  - the call returns 0 (no buffers are allocated, so -EBUSY never applies),
**  - the TPG is allocated, its fourcc is decoded_fmt's pixelformat,
**  - decoded_fmt's pixelformat is one of the coded format's decoded formats
**    and current_codec matches coded_fmt's pixelformat.
** Expected green.
**
** test_video_s_fmt_enomem.c builds this file with VV_FAULTS: each call may
** also find tpg_alloc failing (vzalloc returning NULL).  Property there:
** a call that returns 0 leaves the TPG allocated (else the next frame draws
** on a freed TPG).  Suspect (from reading): visl_s_fmt_vid_cap ignores
** visl_tpg_init's return value and returns 0; expected red. */
#include "visl_video_harness.h"

#ifndef VV_FAULTS
#define VV_FAULTS 0
#endif

static enum visl_codec model_codec (u32 fourcc)
{
  switch (fourcc) {
  case V4L2_PIX_FMT_FWHT_STATELESS: return VISL_CODEC_FWHT;
  case V4L2_PIX_FMT_MPEG2_SLICE:    return VISL_CODEC_MPEG2;
  case V4L2_PIX_FMT_VP8_FRAME:      return VISL_CODEC_VP8;
  case V4L2_PIX_FMT_VP9_FRAME:      return VISL_CODEC_VP9;
  case V4L2_PIX_FMT_H264_SLICE:     return VISL_CODEC_H264;
  case V4L2_PIX_FMT_HEVC_SLICE:     return VISL_CODEC_HEVC;
  case V4L2_PIX_FMT_AV1_FRAME:      return VISL_CODEC_AV1;
  default:                          return VISL_CODEC_NONE;
  }
}

static void test_s_fmt_tpg (hegel_testcase * tc)
{
  struct vv_env e;
  int step, nsteps;

  vh_reset_shim ();
  memset (&e, 0, sizeof e);
  HEGEL_ASSERT (vv_open (tc, &e) == 0, "default format failed");
  HEGEL_ASSERT (e.ctx->tpg.alloced, "TPG not allocated after open");

  nsteps = hegel_draw_int (tc, 1, 12);
  for (step = 0; step < nsteps; step++) {
    struct v4l2_format f;
    const struct visl_coded_format_desc * d;
    int out = HEGEL_DRAW_BOOL (), ret, ok = 0;
    unsigned i;
    char note[96];

    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    vv_draw_format (tc, &f, out ? V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE
                                : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE);
    kshim_tpg_alloc_fail = VV_FAULTS ? HEGEL_DRAW_BOOL () : 0;
    snprintf (note, sizeof note, "step %d: S_FMT(%s) fourcc %08x, tpg_alloc %s", step,
              out ? "OUTPUT" : "CAPTURE", f.fmt.pix_mp.pixelformat,
              kshim_tpg_alloc_fail ? "fails" : "ok");
    hegel_note (tc, note);
    ret = out ? visl_s_fmt_vid_out (&e.file, NULL, &f) : visl_s_fmt_vid_cap (&e.file, NULL, &f);
    hegel_stop_span (tc, 0);

    if (!VV_FAULTS)
      HEGEL_ASSERT (ret == 0, "step %d: S_FMT returned %d", step, ret);
    if (ret != 0)
      continue;
    HEGEL_ASSERT (e.ctx->tpg.alloced,
                  "step %d: S_FMT(%s) returned 0 but the TPG is not allocated", step,
                  out ? "OUTPUT" : "CAPTURE");
    HEGEL_ASSERT (e.ctx->tpg.fourcc == e.ctx->decoded_fmt.fmt.pix_mp.pixelformat,
                  "step %d: TPG fourcc %08x, CAPTURE format %08x", step, e.ctx->tpg.fourcc,
                  e.ctx->decoded_fmt.fmt.pix_mp.pixelformat);
    d = e.ctx->coded_format_desc;
    HEGEL_ASSERT (d && d->pixelformat == e.ctx->coded_fmt.fmt.pix_mp.pixelformat,
                  "step %d: coded_format_desc does not match coded_fmt", step);
    for (i = 0; i < d->num_decoded_fmts; i++)
      ok |= d->decoded_fmts[i] == e.ctx->decoded_fmt.fmt.pix_mp.pixelformat;
    HEGEL_ASSERT (ok, "step %d: CAPTURE format %08x is not a decoded format of %08x", step,
                  e.ctx->decoded_fmt.fmt.pix_mp.pixelformat, d->pixelformat);
    HEGEL_ASSERT (e.ctx->current_codec == model_codec (e.ctx->coded_fmt.fmt.pix_mp.pixelformat),
                  "step %d: current_codec %d for %08x", step, (int) e.ctx->current_codec,
                  e.ctx->coded_fmt.fmt.pix_mp.pixelformat);
  }
}

int main (void)
{
  hegel_run_test_n (test_s_fmt_tpg, VV_FAULTS ? 1000 : 500);
  return 0;
}
