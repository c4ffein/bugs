/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* s5p_mfc_enc_calc_src_size_v6: the encoder's source-plane sizes.
**
** vidioc_s_fmt (s5p_mfc_enc.c) hands luma_size / chroma_size / chroma_size_1
** to userspace as each plane's sizeimage and stride[i] as bytesperline, and
** s5p_mfc_buf_prepare rejects buffers smaller than them.  So for every width
** and height vidioc_try_fmt lets through (v4l_bound_align_image(w, 8, 1920|
** 3840, 1, h, 4, 1080|2160, 1): even values in range) and every raw format
** the variant accepts:
**   P1 (V4L2 plane contract) sizeimage >= bytesperline * plane rows, and
**      bytesperline >= the plane's width in bytes;
**   P2 (macroblock footprint) the hardware fetches whole 16x16 macroblocks,
**      so luma covers stride*ALIGN(h,16) and chroma stride*ALIGN(h,16)/2;
**   P3 (determinism) the result depends only on (variant, format, w, h), not
**      on what the context held before. */

#include "mfc_v6_harness.h"

struct src_sizes { int luma, chroma, chroma1, s0, s1, s2; };

static struct src_sizes run_calc (struct h_env * e, int w, int h, int junk)
{
  struct s5p_mfc_ctx * ctx = e->ctx;
  ctx->img_width = w;
  ctx->img_height = h;
  ctx->luma_size = junk;
  ctx->chroma_size = junk;
  ctx->chroma_size_1 = junk;
  ctx->stride[0] = ctx->stride[1] = ctx->stride[2] = junk;
  s5p_mfc_enc_calc_src_size_v6 (ctx);
  struct src_sizes r = { ctx->luma_size, ctx->chroma_size, ctx->chroma_size_1,
                         ctx->stride[0], ctx->stride[1], ctx->stride[2] };
  return r;
}

static void test_enc_src_size (hegel_testcase * tc)
{
  struct h_env e;
  int vidx = hegel_draw_int (tc, 0, HV_N - 1);
  h_setup (tc, &e, vidx, 0);
  u32 fmt = h_raw_fmt (tc, vidx);
  e.src_fmt.fourcc = fmt;
  e.src_fmt.num_planes = h_is_3plane (fmt) ? 3 : 2;

  int maxw = vidx == HV_V12 ? 3840 : 1920;
  int maxh = vidx == HV_V12 ? 2160 : 1080;
  int w = 2 * hegel_draw_int (tc, 4, maxw / 2);
  int h = 2 * hegel_draw_int (tc, 2, maxh / 2);

  char note[160];
  snprintf (note, sizeof note, "variant=%s fmt=%s %dx%d", h_vname[vidx], h_fmt_name (fmt), w, h);
  hegel_note (tc, note);

  struct src_sizes a = run_calc (&e, w, h, 0);
  int three = h_is_3plane (fmt);
  long long rows = h, crows = h / 2;
  long long mb_rows = ALIGN (h, 16), mb_crows = ALIGN (h, 16) / 2;

  /* P1 */
  HEGEL_ASSERT (a.s0 >= w, "luma bytesperline %d < width %d", a.s0, w);
  HEGEL_ASSERT ((long long) a.luma >= (long long) a.s0 * rows,
                "luma sizeimage %d < bytesperline %d * height %lld", a.luma, a.s0, rows);
  if (three) {
    HEGEL_ASSERT (a.s1 >= w / 2 && a.s2 >= w / 2,
                  "chroma bytesperline %d/%d < width/2 %d", a.s1, a.s2, w / 2);
    HEGEL_ASSERT ((long long) a.chroma >= (long long) a.s1 * crows,
                  "Cb sizeimage %d < %d * %lld", a.chroma, a.s1, crows);
    HEGEL_ASSERT ((long long) a.chroma1 >= (long long) a.s2 * crows,
                  "Cr sizeimage %d < %d * %lld", a.chroma1, a.s2, crows);
  } else {
    HEGEL_ASSERT (a.s1 >= w, "CbCr bytesperline %d < width %d", a.s1, w);
    HEGEL_ASSERT ((long long) a.chroma >= (long long) a.s1 * crows,
                  "CbCr sizeimage %d < bytesperline %d * %lld rows", a.chroma, a.s1, crows);
  }

  /* P2 */
  HEGEL_ASSERT ((long long) a.luma >= (long long) a.s0 * mb_rows,
                "luma %d < stride %d * MB rows %lld", a.luma, a.s0, mb_rows);
  HEGEL_ASSERT ((long long) a.chroma >= (long long) a.s1 * mb_crows,
                "chroma %d < stride %d * MB chroma rows %lld", a.chroma, a.s1, mb_crows);
  if (three)
    HEGEL_ASSERT ((long long) a.chroma1 >= (long long) a.s2 * mb_crows,
                  "chroma_1 %d < stride %d * MB chroma rows %lld", a.chroma1, a.s2, mb_crows);

  /* P3 */
  int junk = hegel_draw_int (tc, 1, 1 << 24);
  struct src_sizes b = run_calc (&e, w, h, junk);
  HEGEL_ASSERT (a.luma == b.luma && a.chroma == b.chroma && a.s0 == b.s0 && a.s1 == b.s1,
                "sizes depend on stale context: luma %d/%d chroma %d/%d stride %d/%d %d/%d",
                a.luma, b.luma, a.chroma, b.chroma, a.s0, b.s0, a.s1, b.s1);
  if (three)
    HEGEL_ASSERT (a.chroma1 == b.chroma1 && a.s2 == b.s2,
                  "3rd plane depends on stale context: %d/%d stride %d/%d",
                  a.chroma1, b.chroma1, a.s2, b.s2);

  HEGEL_ASSERT (h_oob_count == 0, "register access outside window");
}

int main (void)
{
  hegel_run_test_n (test_enc_src_size, 1000);
  return 0;
}
