/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* s5p_mfc_dec_calc_dpb_size_v6: decoded-picture-buffer plane sizes.
**
** s5p_mfc_handle_seq_done (s5p_mfc.c) reads the stream's display size from
** the hardware and calls dec_calc_dpb_size; s5p_mfc_queue_setup then sizes
** the CAPTURE buffers with luma_size / chroma_size / chroma_size_1, and
** s5p_mfc_set_dec_frame_buffer_v6 tells the hardware those sizes.  For every
** decoder codec, every CAPTURE format the variant offers (including the v6/v7
** default NV12MT_16X16 set by s5p_mfc_dec_init) and every display size:
**   P1 (plane contract) each plane holds stride * plane rows (ceil(h/2)
**      chroma rows; odd sizes only for VP8/VP9 streams);
**   P2 (macroblock footprint) the hardware writes whole macroblocks:
**      luma >= stride*ALIGN(h,16), chroma >= stride*ALIGN(h,16)/2;
**   P3 (determinism) the sizes depend only on (variant, format, codec, w, h),
**      not on what the context held before (a resolution change reuses ctx);
**   P4 H.264/HEVC get a non-zero motion-vector buffer size. */

#include "mfc_v6_harness.h"

struct dpb { int luma, chroma, chroma1, mv, s0, s1, s2; };

static struct dpb run_calc (struct h_env * e, int w, int h, int junk)
{
  struct s5p_mfc_ctx * ctx = e->ctx;
  ctx->img_width = w;
  ctx->img_height = h;
  ctx->luma_size = ctx->chroma_size = ctx->chroma_size_1 = ctx->mv_size = junk;
  ctx->stride[0] = ctx->stride[1] = ctx->stride[2] = junk;
  s5p_mfc_dec_calc_dpb_size_v6 (ctx);
  struct dpb r = { ctx->luma_size, ctx->chroma_size, ctx->chroma_size_1, ctx->mv_size,
                   ctx->stride[0], ctx->stride[1], ctx->stride[2] };
  return r;
}

static void test_dec_dpb_size (hegel_testcase * tc)
{
  struct h_env e;
  int vidx = hegel_draw_int (tc, 0, HV_N - 1);
  h_setup (tc, &e, vidx, 0);
  int codec = h_dec_codec (tc, vidx);
  e.ctx->codec_mode = codec;
  e.ctx->type = MFCINST_DECODER;
  u32 fmt = h_raw_fmt (tc, vidx);
  e.dst_fmt.fourcc = fmt;

  int maxw = vidx >= HV_V8 ? 4096 : 1920;
  int maxh = vidx >= HV_V8 ? 2304 : 1088;
  int any_size = codec == S5P_MFC_CODEC_VP8_DEC || codec == S5P_MFC_CODEC_VP9_DEC;
  int w, h;
  if (any_size) {
    w = hegel_draw_int (tc, 16, maxw);
    h = hegel_draw_int (tc, 16, maxh);
  } else {
    w = 2 * hegel_draw_int (tc, 8, maxw / 2);
    h = 2 * hegel_draw_int (tc, 8, maxh / 2);
  }

  char note[160];
  snprintf (note, sizeof note, "variant=%s codec=%d fmt=%s %dx%d", h_vname[vidx], codec,
            h_fmt_name (fmt), w, h);
  hegel_note (tc, note);

  struct dpb a = run_calc (&e, w, h, 0);
  int three = h_is_3plane (fmt);
  int tiled = fmt == V4L2_PIX_FMT_NV12MT_16X16;
  long long crows = (h + 1) / 2;
  long long mb_rows = ALIGN (h, 16), mb_crows = ALIGN (h, 16) / 2;
  long long s0 = tiled ? ALIGN (w, 16) : a.s0;
  long long s1 = tiled ? ALIGN (w, 16) : a.s1;

  /* P1 */
  if (!tiled)
    HEGEL_ASSERT (a.s0 >= w, "luma stride %d < width %d", a.s0, w);
  HEGEL_ASSERT ((long long) a.luma >= s0 * h, "luma size %d < %lld * %d", a.luma, s0, h);
  HEGEL_ASSERT ((long long) a.chroma >= s1 * crows, "chroma size %d < %lld * %lld rows",
                a.chroma, s1, crows);
  if (three) {
    HEGEL_ASSERT (a.s1 >= (w + 1) / 2 && a.s2 >= (w + 1) / 2,
                  "chroma strides %d/%d < ceil(w/2) %d", a.s1, a.s2, (w + 1) / 2);
    HEGEL_ASSERT ((long long) a.chroma1 >= (long long) a.s2 * crows,
                  "chroma_1 size %d < %d * %lld", a.chroma1, a.s2, crows);
  }

  /* P2 */
  HEGEL_ASSERT ((long long) a.luma >= s0 * mb_rows, "luma %d < stride %lld * MB rows %lld",
                a.luma, s0, mb_rows);
  HEGEL_ASSERT ((long long) a.chroma >= s1 * mb_crows,
                "chroma %d < stride %lld * MB chroma rows %lld", a.chroma, s1, mb_crows);
  if (three)
    HEGEL_ASSERT ((long long) a.chroma1 >= (long long) a.s2 * mb_crows,
                  "chroma_1 %d < stride %d * MB chroma rows %lld", a.chroma1, a.s2, mb_crows);

  /* P3 */
  int junk = hegel_draw_int (tc, 1, 1 << 24);
  struct dpb b = run_calc (&e, w, h, junk);
  HEGEL_ASSERT (a.luma == b.luma && a.chroma == b.chroma && a.mv == b.mv,
                "sizes depend on stale context: luma %d/%d chroma %d/%d mv %d/%d",
                a.luma, b.luma, a.chroma, b.chroma, a.mv, b.mv);
  if (three)
    HEGEL_ASSERT (a.chroma1 == b.chroma1, "chroma_1 depends on stale context: %d/%d",
                  a.chroma1, b.chroma1);

  /* P4 */
  if (codec == S5P_MFC_CODEC_H264_DEC || codec == S5P_MFC_CODEC_H264_MVC_DEC
      || codec == S5P_MFC_CODEC_HEVC_DEC)
    HEGEL_ASSERT (a.mv > 0, "mv_size %d for codec %d", a.mv, codec);

  HEGEL_ASSERT (h_oob_count == 0, "register access outside window");
}

int main (void)
{
  hegel_run_test_n (test_dec_dpb_size, 1000);
  return 0;
}
