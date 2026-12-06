/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Decoder internal buffers: after the header is parsed the driver computes
** the DPB sizes (dec_calc_dpb_size), reads pb_count / mv_count / (v10+) the
** minimum scratch size from the hardware (s5p_mfc_handle_seq_done), sizes
** bank1 in s5p_mfc_alloc_codec_buffers_v6 and then s5p_mfc_set_dec_frame_
** buffer_v6 carves bank1 into the scratch buffer, mv_count motion-vector
** buffers (each start 16-aligned) and, for VP9, the static buffer, and
** programs the CAPTURE buffer addresses.
**
** Properties, for every variant / decoder codec / CAPTURE format / size and
** hardware-reported counts:
**   P1 set_dec_frame_buffer_v6 succeeds on what alloc_codec_buffers_v6 sized;
**   P2 every region it programs lies inside bank1, P3 none overlap;
**   P4 the DPB address registers read back the CAPTURE buffer cookies, one per
**      buffer, without aliasing;
**   P5 every register access hits the register window.
** Hardware-reported minimum scratch sizes are drawn both 16-byte aligned and
** arbitrary (an assert per case, so the two shrink separately). */

#include "mfc_v6_harness.h"

#define MAXR 80

static void test_dec_frame_layout (hegel_testcase * tc)
{
  struct h_env e;
  int vidx = hegel_draw_int (tc, 0, HV_N - 1);
  h_setup (tc, &e, vidx, 0);
  struct s5p_mfc_ctx * ctx = e.ctx;
  struct s5p_mfc_dev * dev = e.dev;
  const struct s5p_mfc_regs * r = dev->mfc_regs;

  int codec = h_dec_codec (tc, vidx);
  u32 fmt = h_raw_fmt (tc, vidx);
  e.dst_fmt.fourcc = fmt;
  ctx->type = MFCINST_DECODER;
  ctx->codec_mode = codec;
  int maxw = vidx >= HV_V8 ? 4096 : 1920;
  int maxh = vidx >= HV_V8 ? 2304 : 1088;
  ctx->img_width = 2 * hegel_draw_int (tc, 8, maxw / 2);
  ctx->img_height = 2 * hegel_draw_int (tc, 8, maxh / 2);
  s5p_mfc_dec_calc_dpb_size_v6 (ctx);

  int uses_mv = codec == S5P_MFC_CODEC_H264_DEC || codec == S5P_MFC_CODEC_H264_MVC_DEC
                || codec == S5P_MFC_CODEC_HEVC_DEC;
  ctx->pb_count = hegel_draw_int (tc, 1, 16);
  ctx->mv_count = uses_mv ? hegel_draw_int (tc, 1, 32) : 0;
  int total = ctx->pb_count + hegel_draw_int (tc, 0, MFC_MAX_EXTRA_DPB);
  if (total > MFC_MAX_BUFFERS)
    total = MFC_MAX_BUFFERS;
  ctx->total_dpb_count = total;
  int scratch_aligned = 1;
  if (vidx >= HV_V10) {
    scratch_aligned = hegel_draw_bool (tc);
    int s = hegel_draw_int (tc, 4096, 4 << 20);
    ctx->scratch_buf_size = scratch_aligned ? (size_t) (s & ~15) : (size_t) s;
  }
  for (int i = 0; i < total; i++) {
    ctx->dst_bufs[i].cookie.raw.luma = 0x80000000u + 0x01000000u * (size_t) i;
    ctx->dst_bufs[i].cookie.raw.chroma = 0x80800000u + 0x01000000u * (size_t) i;
    ctx->dst_bufs[i].cookie.raw.chroma_1 = 0x80c00000u + 0x01000000u * (size_t) i;
  }

  char note[220];
  snprintf (note, sizeof note,
            "variant=%s codec=%d fmt=%s %dx%d pb=%d total=%d mv_count=%d mv_size=%d scratch=%zu",
            h_vname[vidx], codec, h_fmt_name (fmt), ctx->img_width, ctx->img_height,
            ctx->pb_count, total, ctx->mv_count, ctx->mv_size, ctx->scratch_buf_size);
  hegel_note (tc, note);

  int ret = s5p_mfc_alloc_codec_buffers_v6 (ctx);
  HEGEL_ASSERT (ret == 0, "alloc_codec_buffers_v6 returned %d", ret);

  ret = s5p_mfc_set_dec_frame_buffer_v6 (ctx);
  /* P1 */
  if (scratch_aligned)
    HEGEL_ASSERT (ret == 0, "set_dec_frame_buffer_v6 returned %d (bank1.size=%zu scratch=%zu "
                  "mv %d x %d)", ret, ctx->bank1.size, ctx->scratch_buf_size, ctx->mv_count,
                  ctx->mv_size);
  else
    HEGEL_ASSERT (ret == 0, "unaligned hw scratch: set_dec_frame_buffer_v6 returned %d "
                  "(bank1.size=%zu scratch=%zu mv %d x %d)", ret, ctx->bank1.size,
                  ctx->scratch_buf_size, ctx->mv_count, ctx->mv_size);
  /* P5 */
  HEGEL_ASSERT (h_oob_count == 0, "%d register access(es) outside the window, first %s at %#lx",
                h_oob_count, h_oob_write ? "write" : "read", (unsigned long) h_oob_addr);

  /* P4 */
  for (int i = 0; i < total; i++) {
    u32 l = h_rd ((char *) r->d_first_plane_dpb + 4 * i);
    u32 c = h_rd ((char *) r->d_second_plane_dpb + 4 * i);
    HEGEL_ASSERT (l == (u32) ctx->dst_bufs[i].cookie.raw.luma
                  && c == (u32) ctx->dst_bufs[i].cookie.raw.chroma,
                  "DPB[%d] registers read %#x/%#x, expected %#x/%#x", i, l, c,
                  (u32) ctx->dst_bufs[i].cookie.raw.luma,
                  (u32) ctx->dst_bufs[i].cookie.raw.chroma);
    if (h_is_3plane (fmt)) {
      u32 c1 = h_rd ((char *) r->d_third_plane_dpb + 4 * i);
      HEGEL_ASSERT (c1 == (u32) ctx->dst_bufs[i].cookie.raw.chroma_1,
                    "DPB[%d] third plane register %#x != %#x", i, c1,
                    (u32) ctx->dst_bufs[i].cookie.raw.chroma_1);
    }
  }

  if (ctx->bank1.size == 0)
    return;   /* nothing carved (MPEG-2): P1 already covered the size check */

  struct h_region reg[MAXR];
  int n = 0;
  reg[n++] = (struct h_region) { h_rd (r->d_scratch_buffer_addr), ctx->scratch_buf_size,
                                 "scratch", 0 };
  for (int i = 0; i < ctx->mv_count && n < MAXR - 1; i++)
    reg[n++] = (struct h_region) { h_rd ((char *) r->d_mv_buffer + 4 * i), (u64) ctx->mv_size,
                                   "mv", i };
  if (codec == S5P_MFC_CODEC_VP9_DEC)
    reg[n++] = (struct h_region) { h_rd (r->d_static_buffer_addr), DEC_VP9_STATIC_BUFFER_SIZE,
                                   "vp9-static", 0 };

  u64 lo = ctx->bank1.dma, hi = (u64) ctx->bank1.dma + ctx->bank1.size;
  for (int i = 0; i < n; i++) {
    if (reg[i].size == 0)
      continue;
    /* P2 */
    HEGEL_ASSERT (reg[i].start >= lo && reg[i].start + reg[i].size <= hi,
                  "%s[%d] [%#llx,+%#llx) outside bank1 [%#llx,%#llx)", reg[i].what, reg[i].idx,
                  (unsigned long long) reg[i].start, (unsigned long long) reg[i].size,
                  (unsigned long long) lo, (unsigned long long) hi);
    if (reg[i].what[0] == 'm')
      HEGEL_ASSERT (reg[i].start % 16 == 0, "mv[%d] at %#llx not 16-aligned", reg[i].idx,
                    (unsigned long long) reg[i].start);
    /* P3 */
    for (int j = 0; j < i; j++) {
      if (reg[j].size == 0)
        continue;
      int disjoint = reg[i].start + reg[i].size <= reg[j].start
                     || reg[j].start + reg[j].size <= reg[i].start;
      HEGEL_ASSERT (disjoint, "%s[%d] overlaps %s[%d]", reg[i].what, reg[i].idx,
                    reg[j].what, reg[j].idx);
    }
  }
}

int main (void)
{
  hegel_run_test_n (test_dec_frame_layout, 1000);
  return 0;
}
