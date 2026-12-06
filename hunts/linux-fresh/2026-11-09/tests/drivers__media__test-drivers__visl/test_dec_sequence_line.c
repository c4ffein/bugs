/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_tpg_fill_sequence: the first text line of every decoded frame,
** "[stream time: HH:MM:SS:mmm ]sequence:<n> timestamp:<ts> field:<f>".
** Properties:
**  - sequence and timestamp are the CAPTURE buffer's;
**  - with tpg_verbose the stream time is the time since CAPTURE streamon
**    (HZ = 1000 in the shim, so a jiffy is a millisecond), wrapped at 24 h;
**  - the field label names a top or bottom field only for a buffer whose
**    field is V4L2_FIELD_TOP or V4L2_FIELD_BOTTOM.
**
** Suspect (from reading): the label is
**   field == ALTERNATE ? (field == TOP ? " top" : " bottom") : "none",
** so the inner test is dead: a TOP buffer prints "none" and an ALTERNATE
** buffer always prints " bottom".  Latent through visl_device_run as it
** stands (visl forces the CAPTURE field to V4L2_FIELD_NONE in try_fmt), so
** this is a contract check of the helper.  Expected red (field ALTERNATE). */
#include "visl_dec_harness.h"

static void test_sequence_line (hegel_testcase * tc)
{
  struct visl_ctx * ctx;
  struct visl_run run;
  struct vb2_v4l2_buffer * dst;
  char * buf, * p;
  size_t bufsz = TPG_STR_BUF_SZ;
  unsigned field, seq;
  u64 ts, ms = 0;
  unsigned long long got_ts;
  unsigned got_seq;
  char label[32];

  vh_reset_shim ();
  ctx = vh_ctx_new (tc, VISL_CODEC_NONE);
  dst = vh_buffer_new (tc, &ctx->fh.m2m_ctx->cap_q_ctx.q, 0, 1);
  memset (&run, 0, sizeof run);
  run.dst = dst;
  field = hegel_draw_int (tc, V4L2_FIELD_ANY, V4L2_FIELD_INTERLACED_BT);
  seq = (unsigned) hegel_draw_u64 (tc, 0, UINT32_MAX);
  ts = hegel_draw_u64 (tc, 0, INT64_MAX);
  dst->field = field;
  dst->sequence = seq;
  dst->vb2_buf.timestamp = ts;
  tpg_verbose = HEGEL_DRAW_BOOL ();
  if (tpg_verbose) {
    ctx->capture_streamon_jiffies = hegel_draw_u64 (tc, 0, INT64_MAX / 2);
    ms = hegel_draw_u64 (tc, 0, UINT32_MAX);
    kshim_jiffies = ctx->capture_streamon_jiffies + ms;
  }

  buf = malloc (bufsz);
  visl_tpg_fill_sequence (ctx, &run, buf, bufsz);
  p = buf;

  if (tpg_verbose) {
    int hh, mm, ss, mmm, n = 0;
    HEGEL_ASSERT (sscanf (p, "stream time: %d:%d:%d:%d %n", &hh, &mm, &ss, &mmm, &n) == 4
                  && n > 0, "no stream time in '%s'", buf);
    HEGEL_ASSERT (hh == (int) ((ms / 3600000) % 24) && mm == (int) ((ms / 60000) % 60)
                  && ss == (int) ((ms / 1000) % 60) && mmm == (int) (ms % 1000),
                  "stream time %02d:%02d:%02d:%03d for %llu ms", hh, mm, ss, mmm,
                  (unsigned long long) ms);
    p += n;
  }
  HEGEL_ASSERT (sscanf (p, "sequence:%u timestamp:%llu field:%31[a-z ]", &got_seq, &got_ts,
                        label) == 3, "unparsable '%s'", buf);
  HEGEL_ASSERT (got_seq == seq, "sequence %u printed as %u", seq, got_seq);
  HEGEL_ASSERT (got_ts == ts, "timestamp %llu printed as %llu", (unsigned long long) ts, got_ts);
  if (strstr (label, "top") || strstr (label, "bottom"))
    HEGEL_ASSERT (field == V4L2_FIELD_TOP || field == V4L2_FIELD_BOTTOM,
                  "field %u labelled '%s'", field, label);
  free (buf);
}

int main (void)
{
  hegel_run_test_n (test_sequence_line, 1000);
  return 0;
}
