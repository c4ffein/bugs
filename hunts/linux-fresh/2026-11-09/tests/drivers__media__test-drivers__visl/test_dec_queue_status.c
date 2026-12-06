/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* visl_tpg_fill with tpg_verbose: the "Output queue status:" and "Capture
** queue status:" sections draw one text line per buffer of each queue.
** Property: every buffer the queue holds (vb2_get_buffer(q, i) != NULL)
** gets its own line, "index: <i>, state: ..." (OUTPUT) or "index: <i>,
** status: ..." (CAPTURE), and no line is empty or longer than the string
** buffer.  Queues are drawn dense (0..n-1, after REQBUFS) or sparse (any
** subset of the 32 slots, after VIDIOC_REMOVE_BUFS, which visl wires up).
** OUTPUT buffers have one plane, as visl's queue_setup imposes.
**
** Suspects (from reading, visl-dec.c visl_tpg_fill):
**  - both loops run i < vb2_get_num_buffers(q), a count of buffers, while
**    i is a slot index: in a sparse queue the buffers in slots >= count are
**    never shown;
**  - `len` is only reset before each loop, not per line, so every line is
**    appended after the previous ones in the 2048-byte buffer; after ~20
**    OUTPUT buffers (~90 characters each) the remaining room is gone and
**    the later lines come out empty.
** Expected red on both. */
#include "visl_dec_harness.h"

static int find_line (const char * prefix)
{
  int i;
  size_t l = strlen (prefix);
  for (i = 0; i < kshim_text_n; i++)
    if (strncmp (kshim_text[i], prefix, l) == 0)
      return i;
  return -1;
}

static void check_queue (struct vb2_queue * q, const char * key, const char * name)
{
  unsigned i;
  for (i = 0; i < q->max_num_buffers; i++) {
    char prefix[64];
    if (!vb2_get_buffer (q, i))
      continue;
    snprintf (prefix, sizeof prefix, "index: %u, %s: ", i, key);
    HEGEL_ASSERT (find_line (prefix) >= 0,
                  "%s queue: buffer %u (of %u) has no status line",
                  name, i, vb2_get_num_buffers (q));
  }
}

static void test_queue_status (hegel_testcase * tc)
{
  struct visl_ctx * ctx;
  struct visl_run run;
  struct vb2_queue * out_q, * cap_q;
  struct vb2_v4l2_buffer * dst;
  uint32_t out_mask, cap_mask;
  char note[128];
  int i;

  vh_reset_shim ();
  ctx = vh_ctx_new (tc, VISL_CODEC_NONE);
  out_q = &ctx->fh.m2m_ctx->out_q_ctx.q;
  cap_q = &ctx->fh.m2m_ctx->cap_q_ctx.q;
  out_mask = vh_draw_index_mask (tc, VH_MAX_BUFS);
  cap_mask = vh_draw_index_mask (tc, VH_MAX_BUFS);
  vh_queue_populate (tc, out_q, out_mask, 1, INT64_MAX);
  vh_queue_populate (tc, cap_q, cap_mask, 1, INT64_MAX);
  run = vh_controls_new (tc, ctx, VISL_CODEC_NONE, INT64_MAX);
  dst = vh_buffer_new (tc, cap_q, 0, 1);
  run.dst = dst;
  tpg_verbose = true;
  snprintf (note, sizeof note, "OUTPUT slots 0x%08x (%u buffers), CAPTURE slots 0x%08x (%u)",
            out_mask, vb2_get_num_buffers (out_q), cap_mask, vb2_get_num_buffers (cap_q));
  hegel_note (tc, note);

  visl_tpg_fill (ctx, &run);

  HEGEL_ASSERT (!kshim_tpg_use_after_free, "TPG used while not allocated");
  check_queue (out_q, "state", "OUTPUT");
  check_queue (cap_q, "status", "CAPTURE");
  for (i = 0; i < kshim_text_n; i++)
    HEGEL_ASSERT (strlen (kshim_text[i]) < TPG_STR_BUF_SZ,
                  "text line %d is %zu characters", i, strlen (kshim_text[i]));
}

int main (void)
{
  hegel_run_test_n (test_queue_status, 1000);
  return 0;
}
