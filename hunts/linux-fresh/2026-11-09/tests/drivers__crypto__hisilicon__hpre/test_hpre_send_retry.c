/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_send (hpre_crypto.c): queue submission with retry on -EBUSY.  Against a model,
** for any script of queue answers (0, -EBUSY, other errors):
**   - it stops at the first answer that is not -EBUSY, or after a bounded number of
**     attempts (HPRE_TRY_SEND_TIMES = 100 retries, i.e. at most 101 attempts);
**   - it returns that last answer;
**   - DFX counters: SEND_CNT += attempts, SEND_BUSY_CNT += number of -EBUSY answers,
**     SEND_FAIL_CNT += 1 iff the result is an error other than -EBUSY. */
#include "hpre_harness.h"

static void
test_send_retry (hegel_testcase *tc)
{
  struct hpre_ctx ctx;
  ctx_init_hw (&ctx, HPRE_V2_ALG_TYPE);

  int busy_run = HEGEL_DRAW_BOOL () ? HEGEL_DRAW_INT (0, 5) : HEGEL_DRAW_INT (95, 130);
  int last;
  switch (HEGEL_DRAW_INT (0, 2)) {
  case 0:  last = 0; break;
  case 1:  last = -EBUSY; break;   /* busy forever */
  default: last = -HEGEL_DRAW_INT (1, 200); break;
  }
  stub_send_script_len = 0;
  for (int i = 0; i < busy_run && i < SEND_SCRIPT_MAX; i++)
    stub_send_script[stub_send_script_len++] = -EBUSY;
  int tail = stub_send_script_len;
  for (int i = tail; i < SEND_SCRIPT_MAX; i++)
    stub_send_script[i] = last;
  stub_send_script_len = SEND_SCRIPT_MAX;
  stub_send_calls = 0;

  /* model */
  int attempts = 0, busy = 0, ret = 0;
  for (attempts = 1; attempts <= HPRE_TRY_SEND_TIMES + 1; attempts++) {
    ret = stub_send_script[attempts - 1];
    if (ret != -EBUSY)
      break;
    busy++;
  }
  if (attempts > HPRE_TRY_SEND_TIMES + 1)
    attempts = HPRE_TRY_SEND_TIMES + 1;
  int fail = ret != 0 && ret != -EBUSY;

  struct hpre_dfx *dfx = g_hpre.debug.dfx;
  s64 s0 = atomic64_read (&dfx[HPRE_SEND_CNT].value);
  s64 b0 = atomic64_read (&dfx[HPRE_SEND_BUSY_CNT].value);
  s64 f0 = atomic64_read (&dfx[HPRE_SEND_FAIL_CNT].value);

  struct hpre_sqe msg;
  memset (&msg, 0, sizeof msg);
  char note[80];
  snprintf (note, sizeof note, "busy_run=%d then %d", busy_run, last);
  hegel_note (tc, note);

  int got = hpre_send (&ctx, &msg);

  HEGEL_ASSERT (got == ret, "returned %d, model %d", got, ret);
  HEGEL_ASSERT (stub_send_calls == attempts, "%d attempts, model %d", stub_send_calls,
                attempts);
  HEGEL_ASSERT (atomic64_read (&dfx[HPRE_SEND_CNT].value) - s0 == attempts,
                "SEND_CNT += %lld, attempts %d",
                (long long) (atomic64_read (&dfx[HPRE_SEND_CNT].value) - s0), attempts);
  HEGEL_ASSERT (atomic64_read (&dfx[HPRE_SEND_BUSY_CNT].value) - b0 == busy,
                "SEND_BUSY_CNT += %lld, busy answers %d",
                (long long) (atomic64_read (&dfx[HPRE_SEND_BUSY_CNT].value) - b0), busy);
  HEGEL_ASSERT (atomic64_read (&dfx[HPRE_SEND_FAIL_CNT].value) - f0 == fail,
                "SEND_FAIL_CNT += %lld, expected %d",
                (long long) (atomic64_read (&dfx[HPRE_SEND_FAIL_CNT].value) - f0), fail);
}

int
main (void)
{
  hegel_run_test_n (test_send_retry, 800);
  return 0;
}
