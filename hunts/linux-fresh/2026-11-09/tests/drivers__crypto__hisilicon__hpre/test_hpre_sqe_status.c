/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_alg_res_post_hf (hpre_crypto.c): decoding a completed hardware descriptor.
** For every dw0 and tag: *kreq is the tag as a pointer, and the result is 0 iff the
** error-type field (dw0 bits 5..15) is 0 and the done field (bits 30..31) is 3
** (HPRE_HW_TASK_DONE); otherwise -EINVAL.  Model written from the field layout the
** request side uses (alg in bits 0..4, done at HPRE_SQE_DONE_SHIFT = 30). */
#include "hpre_harness.h"

static void
test_sqe_status (hegel_testcase *tc)
{
  struct hpre_ctx ctx;
  memset (&ctx, 0, sizeof ctx);
  ctx.dev = &g_pdev.dev;

  u32 alg = (u32) HEGEL_DRAW_INT (0, 31);
  u32 err = HEGEL_DRAW_BOOL () ? 0 : (u32) HEGEL_DRAW_INT (0, 0x7ff);
  u32 mid = (u32) HEGEL_DRAW_INT (0, 0x3fff);      /* bits 16..29 */
  u32 done = (u32) HEGEL_DRAW_INT (0, 3);
  u32 dw0 = alg | (err << 5) | (mid << 16) | (done << 30);
  u64 tag = HEGEL_DRAW_U64 ();

  struct hpre_sqe sqe;
  memset (&sqe, 0, sizeof sqe);
  sqe.dw0 = cpu_to_le32 (dw0);
  sqe.tag = cpu_to_le64 (tag);

  char msg[80];
  snprintf (msg, sizeof msg, "dw0=%#x tag=%#llx", dw0, (unsigned long long) tag);
  hegel_note (tc, msg);

  void *kreq = (void *) 1;
  int ret = hpre_alg_res_post_hf (&ctx, &sqe, &kreq);

  int want = (err == 0 && done == 3) ? 0 : -EINVAL;
  HEGEL_ASSERT (ret == want, "dw0 %#x: returned %d, expected %d", dw0, ret, want);
  HEGEL_ASSERT (kreq == (void *) (uintptr_t) tag, "kreq %p, tag %#llx", kreq,
                (unsigned long long) tag);
}

int
main (void)
{
  hegel_run_test_n (test_sqe_status, 1000);
  return 0;
}
