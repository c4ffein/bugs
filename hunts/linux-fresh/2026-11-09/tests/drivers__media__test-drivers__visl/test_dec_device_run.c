/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_device_run, the m2m job of every codec, end to end (TPG text,
** traces compiled out, bitstream debugfs off): with every control of the
** codec registered (reference timestamps drawn, AV1 ref_frame_idx in its
** spec range 0..7) and small queues (<= 8 buffers, so the queue-status
** overflow of test_dec_queue_status.c stays out of the way), check:
**  - no ASan / UBSan report, no WARN;
**  - the job finishes exactly once, with VB2_BUF_STATE_DONE;
**  - the CAPTURE buffer gets the OUTPUT buffer's timestamp, and the
**    sequence numbers of the two queues, which then advance by one;
**  - the TPG is allocated whenever visl draws on it;
**  - the first text line is the sequence line, every line fits the
**    2048-byte string buffer;
**  - H.264 / HEVC: the codec line shows pic_order_cnt_lsb / _val.
** Expected green. */
#include "visl_dec_harness.h"

static void test_device_run (hegel_testcase * tc)
{
  enum visl_codec codec;
  struct visl_ctx * ctx;
  struct visl_run run;
  struct vb2_queue * out_q, * cap_q;
  struct vb2_v4l2_buffer * src, * dst;
  unsigned seq_src, seq_dst, got_seq;
  u64 src_ts;
  int i;
  char note[64];

  vh_reset_shim ();
  codec = (enum visl_codec) hegel_draw_int (tc, VISL_CODEC_NONE, VISL_CODEC_AV1);
  ctx = vh_ctx_new (tc, codec);
  out_q = &ctx->fh.m2m_ctx->out_q_ctx.q;
  cap_q = &ctx->fh.m2m_ctx->cap_q_ctx.q;
  vh_queue_populate (tc, out_q, vh_draw_index_mask (tc, 8), 1, INT64_MAX);
  vh_queue_populate (tc, cap_q, vh_draw_index_mask (tc, 8), 1, INT64_MAX);
  tpg_verbose = HEGEL_DRAW_BOOL ();
  run = vh_controls_new (tc, ctx, codec, INT64_MAX);
  snprintf (note, sizeof note, "codec %d, tpg_verbose %d", (int) codec, (int) tpg_verbose);
  hegel_note (tc, note);

  /* The job's buffers: slot 8 and 9 (outside the drawn queues' slots). */
  src = vh_buffer_new (tc, out_q, 8, 1);
  dst = vh_buffer_new (tc, cap_q, 9, 1);
  src_ts = hegel_draw_u64 (tc, 0, INT64_MAX);
  src->vb2_buf.timestamp = src_ts;
  src->vb2_buf.planes[0].bytesused = hegel_draw_int (tc, 0, 4096);
  ctx->fh.m2m_ctx->kshim_src = src;
  ctx->fh.m2m_ctx->kshim_dst = dst;
  seq_src = (unsigned) hegel_draw_u64 (tc, 0, UINT32_MAX);
  seq_dst = (unsigned) hegel_draw_u64 (tc, 0, UINT32_MAX);
  ctx->q_data[V4L2_M2M_SRC].sequence = seq_src;
  ctx->q_data[V4L2_M2M_DST].sequence = seq_dst;
  ctx->capture_streamon_jiffies = 0;
  kshim_jiffies = hegel_draw_u64 (tc, 0, 1u << 30);

  visl_device_run (ctx);

  HEGEL_ASSERT (ctx->fh.m2m_ctx->kshim_jobs_finished == 1, "job finished %d times",
                ctx->fh.m2m_ctx->kshim_jobs_finished);
  HEGEL_ASSERT (ctx->fh.m2m_ctx->kshim_last_state == VB2_BUF_STATE_DONE, "job state %d",
                (int) ctx->fh.m2m_ctx->kshim_last_state);
  HEGEL_ASSERT (dst->vb2_buf.timestamp == src_ts, "CAPTURE timestamp %llu, OUTPUT %llu",
                (unsigned long long) dst->vb2_buf.timestamp, (unsigned long long) src_ts);
  HEGEL_ASSERT (dst->sequence == seq_dst && src->sequence == seq_src,
                "sequences dst %u src %u, expected %u %u", dst->sequence, src->sequence,
                seq_dst, seq_src);
  HEGEL_ASSERT (ctx->q_data[V4L2_M2M_DST].sequence == seq_dst + 1
                && ctx->q_data[V4L2_M2M_SRC].sequence == seq_src + 1,
                "queue sequences did not advance by one");
  HEGEL_ASSERT (!kshim_tpg_use_after_free, "TPG used while not allocated");
  HEGEL_ASSERT (kshim_text_n > 0, "no text drawn");
  {
    const char * l0 = kshim_text[0];
    const char * s = strstr (l0, "sequence:");
    HEGEL_ASSERT (s && sscanf (s, "sequence:%u", &got_seq) == 1 && got_seq == seq_dst,
                  "first line '%s', sequence %u", l0, seq_dst);
  }
  for (i = 0; i < kshim_text_n; i++)
    HEGEL_ASSERT (strlen (kshim_text[i]) < TPG_STR_BUF_SZ, "line %d too long", i);
  if (codec == VISL_CODEC_H264 || codec == VISL_CODEC_HEVC) {
    char want[32];
    if (codec == VISL_CODEC_H264)
      snprintf (want, sizeof want, "H264: %u", (unsigned) run.h264.dpram->pic_order_cnt_lsb);
    else
      snprintf (want, sizeof want, "HEVC: %d", run.hevc.dpram->pic_order_cnt_val);
    HEGEL_ASSERT (kshim_text_n > 1 && strcmp (kshim_text[1], want) == 0,
                  "codec line '%s', want '%s'", kshim_text_n > 1 ? kshim_text[1] : "", want);
  }
}

int main (void)
{
  hegel_run_test_n (test_device_run, 1000);
  return 0;
}
