/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A transfer the hardware reports as failed must not be reported to the
** client as a success.
**
** On INT_ERROR, pt_check_status_trans() records cmd_q->cmd_error and
** pt_do_cmd_complete() logs it, then calls the command callback with
** cmd->ret — the return value of pt_core_perform_passthru(), always 0.  So
** pt_cmd_callback() never sets DMA_ERROR, pt_handle_active_desc() marks the
** descriptor DMA_COMPLETE, and the client callback is invoked with a NULL
** result, i.e. DMA_TRANS_NOERROR.
** Property: for a run of transfers where the hardware fails some (drawn
** error code 1..25), every failed transfer is reported to a
** callback_result client with result != DMA_TRANS_NOERROR, every good one
** with DMA_TRANS_NOERROR, each exactly once.  Expected red?. */
#include "ptdma_harness.h"

struct res {
  int calls;
  enum dmaengine_tx_result result;
};

static struct res results[MAX_CDESC];

static void result_cb (void *param, const struct dmaengine_result *r)
{
  struct res *x = param;
  x->calls++;
  x->result = r ? r->result : DMA_TRANS_NOERROR;
}

static void test_error_status (hegel_testcase *tc)
{
  struct pt_device *pt = pt_setup ();
  memset (results, 0, sizeof (results));
  int n = hegel_draw_int (tc, 1, 8);
  bool failed[MAX_CDESC] = { 0 };
  for (int k = 0; k < n; k++) {
    int i = client_prep (pt, false, 4096, DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
    HEGEL_ASSERT (i == k, "prep failed");
    /* switch this descriptor to a callback_result client before it can complete */
    cl[i].tx->callback = NULL;
    cl[i].tx->callback_result = result_cb;
    cl[i].tx->callback_param = &results[i];
  }
  client_issue (pt);
  char msg[64];
  for (int k = 0; k < n; k++) {
    HEGEL_ASSERT (hw_count == 1, "transfer %d not on the hardware", k);
    int owner = hw_fifo[hw_head].owner;
    u32 code = HEGEL_DRAW_BOOL () ? (u32)hegel_draw_int (tc, 1, 25) : 0;
    snprintf (msg, sizeof (msg), "transfer %d: %s %u", owner, code ? "error" : "ok", code);
    hegel_note (tc, msg);
    if (owner >= 0)
      failed[owner] = code != 0;
    hw_complete (code, false);
  }
  for (int i = 0; i < n; i++) {
    HEGEL_ASSERT (results[i].calls == 1, "transfer %d: %d result callbacks", i, results[i].calls);
    if (failed[i])
      HEGEL_ASSERT (results[i].result != DMA_TRANS_NOERROR,
                    "transfer %d failed on the hardware but was reported DMA_TRANS_NOERROR", i);
    else
      HEGEL_ASSERT (results[i].result == DMA_TRANS_NOERROR, "good transfer %d reported %d", i,
                    results[i].result);
  }
  pt_teardown (pt);
}

int main (void)
{
  hegel_run_test_n (test_error_status, 300);
  return 0;
}
