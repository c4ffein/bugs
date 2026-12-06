/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_get_ref_frames for FWHT, MPEG-2, VP8 and VP9 (the codecs printed
** through visl_print_ts_idx): one line per reference, "<name>: <ts>", plus
** ", vb2_idx: <i>" when tpg_verbose is set and a CAPTURE buffer carries
** that timestamp.  Differential against a model of the lookup (the first
** buffer, by slot, with copied_timestamp set and an equal timestamp, as
** vb2_find_buffer): names in order, timestamps exact, vb2_idx present iff
** the model finds a buffer, and equal to its index.  Timestamps are drawn
** in 0..INT64_MAX (V4L2 timestamps come from a timeval); the full u64
** range is test_dec_print_ts_range.c.  Expected green. */
#include "visl_dec_harness.h"

struct ref { const char * name; u64 ts; };

static int expected_refs (enum visl_codec codec, const struct visl_run * run, struct ref * r)
{
  switch (codec) {
  case VISL_CODEC_FWHT:
    r[0] = (struct ref) { "backwards_ref_ts", run->fwht.params->backward_ref_ts };
    return 1;
  case VISL_CODEC_MPEG2:
    r[0] = (struct ref) { "backward_ref_ts", run->mpeg2.pic->backward_ref_ts };
    r[1] = (struct ref) { "forward_ref_ts", run->mpeg2.pic->forward_ref_ts };
    return 2;
  case VISL_CODEC_VP8:
    r[0] = (struct ref) { "last_ref_ts", run->vp8.frame->last_frame_ts };
    r[1] = (struct ref) { "golden_ref_ts", run->vp8.frame->golden_frame_ts };
    r[2] = (struct ref) { "alt_ref_ts", run->vp8.frame->alt_frame_ts };
    return 3;
  case VISL_CODEC_VP9:
    r[0] = (struct ref) { "last_ref_ts", run->vp9.frame->last_frame_ts };
    r[1] = (struct ref) { "golden_ref_ts", run->vp9.frame->golden_frame_ts };
    r[2] = (struct ref) { "alt_ref_ts", run->vp9.frame->alt_frame_ts };
    return 3;
  default:
    return 0;
  }
}

static void test_ref_frames (hegel_testcase * tc)
{
  static const enum visl_codec codecs[] = {
    VISL_CODEC_FWHT, VISL_CODEC_MPEG2, VISL_CODEC_VP8, VISL_CODEC_VP9,
  };
  enum visl_codec codec;
  struct visl_ctx * ctx;
  struct visl_run run;
  struct vb2_queue * cap_q;
  struct ref refs[3];
  char line[256];
  char * buf;
  int i, n;

  vh_reset_shim ();
  codec = codecs[hegel_draw_int (tc, 0, 3)];
  ctx = vh_ctx_new (tc, codec);
  cap_q = &ctx->fh.m2m_ctx->cap_q_ctx.q;
  vh_queue_populate (tc, cap_q, vh_draw_index_mask (tc, VH_MAX_BUFS), 1, INT64_MAX);
  tpg_verbose = HEGEL_DRAW_BOOL ();
  run = vh_controls_new (tc, ctx, codec, INT64_MAX);
  n = expected_refs (codec, &run, refs);

  buf = calloc (1, TPG_STR_BUF_SZ);
  visl_get_ref_frames (ctx, (u8 *) buf, TPG_STR_BUF_SZ, &run);

  HEGEL_ASSERT (vh_line (buf, 0, line, sizeof line) && strcmp (line, "Reference frames:") == 0,
                "first line '%s'", line);
  for (i = 0; i < n; i++) {
    char want[160];
    int idx = vh_model_find (cap_q, refs[i].ts);
    if (tpg_verbose && idx >= 0)
      snprintf (want, sizeof want, "%s: %llu, vb2_idx: %d", refs[i].name,
                (unsigned long long) refs[i].ts, idx);
    else
      snprintf (want, sizeof want, "%s: %llu", refs[i].name, (unsigned long long) refs[i].ts);
    HEGEL_ASSERT (vh_line (buf, 1 + i, line, sizeof line), "line %d (%s) missing", i,
                  refs[i].name);
    HEGEL_ASSERT (strcmp (line, want) == 0, "codec %d ref %d: got '%s', want '%s'",
                  (int) codec, i, line, want);
  }
  HEGEL_ASSERT (!vh_line (buf, 1 + n, line, sizeof line), "extra line '%s'", line);
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_ref_frames, 1000);
  return 0;
}
