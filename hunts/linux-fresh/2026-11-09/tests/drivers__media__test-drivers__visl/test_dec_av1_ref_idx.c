/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_get_ref_frames, AV1 branch: the seven references are printed as
** reference_frame_ts[ref_frame_idx[k]].  Property: every timestamp visl
** prints is one of the frame's eight reference_frame_ts entries, i.e. visl
** never reads outside reference_frame_ts[8].
**
** ref_frame_idx is __s8 in struct v4l2_ctrl_av1_frame and comes from the
** userspace control payload.  validate_av1_frame (v4l2-ctrls-core.c) checks
** tile info, quantization, segmentation, loop filter, cdef, loop
** restoration, flags and superres_denom, but not ref_frame_idx, so any
** value -128..127 reaches visl.  The draw therefore covers the whole __s8
** range (with in-range values well represented).
**
** Detection: the frame is malloc'ed at its exact size and every byte
** outside reference_frame_ts is filled with 0xA5, while the eight drawn
** timestamps stay below 2^62: an index 9..127 reads past the allocation
** (ASan heap-buffer-overflow); an index 8 or a negative one reads in-struct
** canary bytes and prints a value that is not in the reference list
** (assertion).  Suspect from reading: visl-dec.c ~188-226, no range check. */
#include "visl_dec_harness.h"

static const char * const ref_names[7] = {
  "ref_last_ts", "ref_last2_ts", "ref_last3_ts", "ref_golden_ts",
  "ref_bwd_ts", "ref_alt2_ts", "ref_alt_ts",
};

static void test_av1_ref_idx (hegel_testcase * tc)
{
  struct visl_ctx * ctx;
  struct visl_run run;
  struct v4l2_ctrl_av1_frame * f;
  char line[256], note[160];
  char * buf;
  unsigned i, k;

  vh_reset_shim ();
  ctx = vh_ctx_new (tc, VISL_CODEC_AV1);
  vh_queue_populate (tc, &ctx->fh.m2m_ctx->cap_q_ctx.q,
                     vh_draw_index_mask (tc, 8), 1, (1ULL << 62) - 1);
  run = vh_controls_new (tc, ctx, VISL_CODEC_AV1, (1ULL << 62) - 1);

  /* Replace the frame by a canary-filled exact-size copy. */
  f = malloc (sizeof (*f));
  memset (f, 0xA5, sizeof (*f));
  memcpy (f->reference_frame_ts, run.av1.frame->reference_frame_ts,
          sizeof (f->reference_frame_ts));
  for (k = 0; k < ARRAY_SIZE (f->ref_frame_idx); k++) {
    int v = HEGEL_DRAW_BOOL () ? hegel_draw_int (tc, 0, 7) : hegel_draw_int (tc, -128, 127);
    f->ref_frame_idx[k] = (s8) v;
  }
  run.av1.frame = f;
  snprintf (note, sizeof note, "ref_frame_idx = {%d,%d,%d,%d,%d,%d,%d}",
            f->ref_frame_idx[0], f->ref_frame_idx[1], f->ref_frame_idx[2],
            f->ref_frame_idx[3], f->ref_frame_idx[4], f->ref_frame_idx[5],
            f->ref_frame_idx[6]);
  hegel_note (tc, note);

  buf = calloc (1, TPG_STR_BUF_SZ);
  visl_get_ref_frames (ctx, (u8 *) buf, TPG_STR_BUF_SZ, &run);

  for (k = 0; k < 7; k++) {
    long long got;
    int found = 0;
    size_t nl = strlen (ref_names[k]);
    HEGEL_ASSERT (vh_line (buf, 1 + k, line, sizeof line), "line for %s missing", ref_names[k]);
    HEGEL_ASSERT (strncmp (line, ref_names[k], nl) == 0 && line[nl] == ':',
                  "line %u is '%s', expected %s", k, line, ref_names[k]);
    got = strtoll (line + nl + 1, NULL, 10);
    for (i = 0; i < 8; i++)
      if ((u64) got == f->reference_frame_ts[i])
        found = 1;
    HEGEL_ASSERT (found,
                  "%s printed %lld, not one of reference_frame_ts[0..7] "
                  "(ref_frame_idx[%u] = %d)", ref_names[k], got, k, f->ref_frame_idx[k]);
    if (f->ref_frame_idx[k] >= 0 && f->ref_frame_idx[k] < 8)
      HEGEL_ASSERT ((u64) got == f->reference_frame_ts[f->ref_frame_idx[k]],
                    "%s printed %lld, reference_frame_ts[%d] is %llu", ref_names[k], got,
                    f->ref_frame_idx[k],
                    (unsigned long long) f->reference_frame_ts[f->ref_frame_idx[k]]);
  }
  free (buf);
  free (f);
}

int main (void)
{
  hegel_run_test_n (test_av1_ref_idx, 1000);
  return 0;
}
