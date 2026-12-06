/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_get_ref_frames, H.264 and HEVC branches: every DPB entry is printed
** as "dpb[i]:<timestamp>" and the timestamp printed must be the entry's
** 64-bit timestamp (reference_ts / timestamp are __u64, nanoseconds from
** v4l2_timeval_to_ns, so any stream past ~4.3 s carries values >= 2^32).
**
** Suspect (from reading, visl-dec.c ~142 / ~165): the entry formats are
** "dpb[%d]:%u..." in a char array passed as a non-literal format, so the
** compiler cannot flag that a u64 is consumed by %u; the printed value is
** the low 32 bits.  Expected red for any timestamp >= 2^32. */
#include "visl_dec_harness.h"

static void test_dpb_ts (hegel_testcase * tc)
{
  enum visl_codec codec;
  struct visl_ctx * ctx;
  struct visl_run run;
  struct vb2_queue * cap_q;
  char line[256];
  char * buf;
  unsigned i, n;

  vh_reset_shim ();
  codec = HEGEL_DRAW_BOOL () ? VISL_CODEC_HEVC : VISL_CODEC_H264;
  ctx = vh_ctx_new (tc, codec);
  cap_q = &ctx->fh.m2m_ctx->cap_q_ctx.q;
  vh_queue_populate (tc, cap_q, vh_draw_index_mask (tc, VH_MAX_BUFS), 1, UINT64_MAX);
  tpg_verbose = HEGEL_DRAW_BOOL ();
  run = vh_controls_new (tc, ctx, codec, UINT64_MAX);
  n = codec == VISL_CODEC_H264 ? ARRAY_SIZE (run.h264.dpram->dpb)
                               : ARRAY_SIZE (run.hevc.dpram->dpb);

  buf = calloc (1, TPG_STR_BUF_SZ);
  hegel_note (tc, codec == VISL_CODEC_H264 ? "codec H264" : "codec HEVC");
  visl_get_ref_frames (ctx, (u8 *) buf, TPG_STR_BUF_SZ, &run);

  HEGEL_ASSERT (vh_line (buf, 0, line, sizeof line) && strcmp (line, "Reference frames:") == 0,
                "first line is '%s'", line);
  for (i = 0; i < n; i++) {
    u64 want = codec == VISL_CODEC_H264 ? run.h264.dpram->dpb[i].reference_ts
                                        : run.hevc.dpram->dpb[i].timestamp;
    int want_idx = vh_model_find (cap_q, want);
    int idx = -1, k = -1, consumed = 0;
    unsigned long long got = 0;
    const char * rest;

    HEGEL_ASSERT (vh_line (buf, 1 + i, line, sizeof line), "dpb line %u missing", i);
    HEGEL_ASSERT (sscanf (line, "dpb[%d]:%llu%n", &k, &got, &consumed) == 2,
                  "dpb line %u unparsable: '%s'", i, line);
    HEGEL_ASSERT (k == (int) i, "dpb line %u is numbered %d", i, k);
    HEGEL_ASSERT (got == want,
                  "dpb[%u] printed timestamp %llu, entry holds %llu ('%s')",
                  i, got, (unsigned long long) want, line);
    rest = line + consumed;
    if (tpg_verbose && want_idx >= 0) {
      HEGEL_ASSERT (sscanf (rest, ", vb2_index: %d", &idx) == 1 && idx == want_idx,
                    "dpb[%u]: expected vb2_index %d, line '%s'", i, want_idx, line);
    } else {
      HEGEL_ASSERT (*rest == 0, "dpb[%u]: unexpected suffix in '%s'", i, line);
    }
  }
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_dpb_ts, 1000);
  return 0;
}
