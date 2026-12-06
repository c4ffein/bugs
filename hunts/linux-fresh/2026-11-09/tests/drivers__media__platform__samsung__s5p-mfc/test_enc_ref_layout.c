/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Encoder internal buffers: s5p_mfc_alloc_codec_buffers_v6 sizes bank1, then
** s5p_mfc_set_enc_ref_buffer_v6 carves it into pb_count luma / chroma / ME
** buffers, the scratch buffer and two TMV halves, programming each start
** address into a register (s5p_mfc_run_init_enc_buffers does exactly this
** pair of calls).
**
** Properties, for every variant, encoder codec it supports, source format,
** frame size try_fmt allows, hardware-reported DPB count and (v10+) minimum
** scratch size:
**   P1 set_enc_ref_buffer_v6 succeeds on what alloc_codec_buffers_v6 sized
**      (no -ENOMEM: the two functions agree on the layout);
**   P2 every programmed region lies inside [bank1.dma, bank1.dma+bank1.size);
**   P3 no two regions overlap;
**   P4 every region starts 16-byte aligned;
**   P5 every register access hits the register window. */

#include "mfc_v6_harness.h"

#define MAXR 64

static void test_enc_ref_layout (hegel_testcase * tc)
{
  struct h_env e;
  int vidx = hegel_draw_int (tc, 0, HV_N - 1);
  h_setup (tc, &e, vidx, 0);
  struct s5p_mfc_ctx * ctx = e.ctx;
  struct s5p_mfc_dev * dev = e.dev;
  const struct s5p_mfc_regs * r = dev->mfc_regs;

  int codec = h_enc_codec (tc, vidx);
  u32 fmt = h_raw_fmt (tc, vidx);
  e.src_fmt.fourcc = fmt;
  int maxw = vidx == HV_V12 ? 3840 : 1920;
  int maxh = vidx == HV_V12 ? 2160 : 1080;
  int w = 2 * hegel_draw_int (tc, 4, maxw / 2);
  int h = 2 * hegel_draw_int (tc, 2, maxh / 2);
  int pb = hegel_draw_int (tc, 1, 16);
  ctx->type = MFCINST_ENCODER;
  ctx->codec_mode = codec;
  ctx->img_width = w;
  ctx->img_height = h;
  ctx->pb_count = pb;
  if (vidx >= HV_V10)
    ctx->scratch_buf_size = hegel_draw_int (tc, 4096, 4 << 20);

  char note[200];
  snprintf (note, sizeof note, "variant=%s codec=%d fmt=%s %dx%d pb_count=%d scratch=%zu",
            h_vname[vidx], codec, h_fmt_name (fmt), w, h, pb, ctx->scratch_buf_size);
  hegel_note (tc, note);

  s5p_mfc_enc_calc_src_size_v6 (ctx);
  int ret = s5p_mfc_alloc_codec_buffers_v6 (ctx);
  HEGEL_ASSERT (ret == 0, "alloc_codec_buffers_v6 returned %d", ret);
  HEGEL_ASSERT (ctx->bank1.size > 0, "bank1.size == 0 for an encoder");

  ret = s5p_mfc_set_enc_ref_buffer_v6 (ctx);
  /* P1 */
  HEGEL_ASSERT (ret == 0, "set_enc_ref_buffer_v6 returned %d (bank1.size=%zu luma=%zu "
                "chroma=%zu me=%zu scratch=%zu tmv=%zu)", ret, ctx->bank1.size,
                ctx->luma_dpb_size, ctx->chroma_dpb_size, ctx->me_buffer_size,
                ctx->scratch_buf_size, ctx->tmv_buffer_size);
  /* P5 */
  HEGEL_ASSERT (h_oob_count == 0, "%d register access(es) outside the window, first %s at %#lx",
                h_oob_count, h_oob_write ? "write" : "read", (unsigned long) h_oob_addr);

  struct h_region reg[MAXR];
  int n = 0;
  for (int i = 0; i < pb; i++) {
    reg[n++] = (struct h_region) { h_rd ((char *) r->e_luma_dpb + 4 * i), ctx->luma_dpb_size,
                                   "luma", i };
    reg[n++] = (struct h_region) { h_rd ((char *) r->e_chroma_dpb + 4 * i),
                                   ctx->chroma_dpb_size, "chroma", i };
    reg[n++] = (struct h_region) { h_rd ((char *) r->e_me_buffer + 4 * i),
                                   ctx->me_buffer_size, "me", i };
  }
  reg[n++] = (struct h_region) { h_rd (r->e_scratch_buffer_addr), ctx->scratch_buf_size,
                                 "scratch", 0 };
  reg[n++] = (struct h_region) { h_rd (r->e_tmv_buffer0), ctx->tmv_buffer_size >> 1, "tmv", 0 };
  reg[n++] = (struct h_region) { h_rd (r->e_tmv_buffer1), ctx->tmv_buffer_size >> 1, "tmv", 1 };

  HEGEL_ASSERT (h_rd (r->e_scratch_buffer_size) == (u32) ctx->scratch_buf_size,
                "scratch size register %u != scratch_buf_size %zu",
                h_rd (r->e_scratch_buffer_size), ctx->scratch_buf_size);

  u64 lo = ctx->bank1.dma, hi = (u64) ctx->bank1.dma + ctx->bank1.size;
  for (int i = 0; i < n; i++) {
    if (reg[i].size == 0)
      continue;
    /* P2 */
    HEGEL_ASSERT (reg[i].start >= lo && reg[i].start + reg[i].size <= hi,
                  "%s[%d] [%#llx,+%#llx) outside bank1 [%#llx,%#llx)", reg[i].what, reg[i].idx,
                  (unsigned long long) reg[i].start, (unsigned long long) reg[i].size,
                  (unsigned long long) lo, (unsigned long long) hi);
    /* P4 */
    HEGEL_ASSERT (reg[i].start % 16 == 0, "%s[%d] at %#llx not 16-byte aligned",
                  reg[i].what, reg[i].idx, (unsigned long long) reg[i].start);
    /* P3 */
    for (int j = 0; j < i; j++) {
      if (reg[j].size == 0)
        continue;
      int disjoint = reg[i].start + reg[i].size <= reg[j].start
                     || reg[j].start + reg[j].size <= reg[i].start;
      HEGEL_ASSERT (disjoint, "%s[%d] [%#llx,+%#llx) overlaps %s[%d] [%#llx,+%#llx)",
                    reg[i].what, reg[i].idx, (unsigned long long) reg[i].start,
                    (unsigned long long) reg[i].size, reg[j].what, reg[j].idx,
                    (unsigned long long) reg[j].start, (unsigned long long) reg[j].size);
    }
  }
}

int main (void)
{
  hegel_run_test_n (test_enc_ref_layout, 1000);
  return 0;
}
