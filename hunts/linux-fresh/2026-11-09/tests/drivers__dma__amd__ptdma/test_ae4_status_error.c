/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ae4_check_status_error() / ae4_log_error() (ptdma-dmaengine.c), the AE4
** counterpart of the PT error path, on any descriptor status and error code.
** Contract, from the code's own comments:
**   - status 0 (not processed) or AE4_DESC_COMPLETED: cmd_error untouched,
**     nothing logged
**   - any other status: cmd_error = err_code; a non-zero code logs one line;
**     codes 1..7 by name, whose "ERR 0N" label matches the code, 8..15
**     "INVALID DESCRIPTOR", 16..31 "FIRMWARE ERROR", 32..63 "FATAL ERROR",
**     64..255 "PTE ERROR"
**   - no read outside ae4_error_codes[] or the queue (ASan)
** Every queue slot index 0..CMD_Q_LEN-1 is exercised.  Expected green: the
** baseline that test_pt_error_log_*.c diverge from. */
#include "ptdma_harness.h"

static void test_ae4_status (hegel_testcase *tc)
{
  shim_reset ();
  shim_mmio_pt = false;
  struct ae4_device *ae4 = shim_zalloc_aligned (sizeof (*ae4));
  struct ae4_cmd_queue *q = &ae4->ae4cmd_q[0];
  struct pt_cmd_queue *cmd_q = &q->cmd_q;
  ae4->pt.ver = AE4_DMA_VERSION;
  ae4->pt.dev = &shim_device;
  cmd_q->pt = &ae4->pt;
  cmd_q->reg_control = shim_regs + CMD_Q_STATUS_INCR;
  /* the queue memory is CMD_Q_LEN 32-byte descriptors, as ae4_core_init sets it up */
  cmd_q->qbase = calloc (CMD_Q_LEN, sizeof (struct ae4dma_desc));
  HEGEL_ASSERT (cmd_q->qbase != NULL, "calloc qbase");

  int idx = hegel_draw_int (tc, 0, CMD_Q_LEN - 1);
  u8 status = (u8)hegel_draw_int (tc, 0, 255);
  u8 err = (u8)hegel_draw_int (tc, 0, 255);
  u32 prev_error = (u32)hegel_draw_int (tc, 0, 3);
  char msg[96];
  snprintf (msg, sizeof (msg), "slot %d status 0x%x err_code 0x%x", idx, status, err);
  hegel_note (tc, msg);

  struct ae4dma_desc *d = (struct ae4dma_desc *)cmd_q->qbase + idx;
  d->dw1.status = status;
  d->dw1.err_code = err;
  cmd_q->cmd_error = prev_error;

  int logs = shim_log_count;
  ae4_check_status_error (q, idx);

  if (status == 0 || status == AE4_DESC_COMPLETED) {
    HEGEL_ASSERT (cmd_q->cmd_error == prev_error, "cmd_error changed on a good status");
    HEGEL_ASSERT (shim_log_count == logs, "logged on a good status");
  } else {
    HEGEL_ASSERT (cmd_q->cmd_error == err, "cmd_error %u, want %u", cmd_q->cmd_error, err);
    HEGEL_ASSERT (shim_log_count == logs + (err != 0), "logged %d lines for err %u",
                  shim_log_count - logs, err);
    if (err >= 1 && err <= 7) {
      unsigned int label = 0;
      HEGEL_ASSERT (sscanf (shim_last_log, "AE4DMA error: ERR %u", &label) == 1 && label == err,
                    "err %u logged as: %s", err, shim_last_log);
    } else if (err >= 8 && err <= 15) {
      HEGEL_ASSERT (strstr (shim_last_log, "INVALID DESCRIPTOR"), "err %u: %s", err, shim_last_log);
    } else if (err >= 16 && err <= 31) {
      HEGEL_ASSERT (strstr (shim_last_log, "FIRMWARE ERROR"), "err %u: %s", err, shim_last_log);
    } else if (err >= 32 && err <= 63) {
      HEGEL_ASSERT (strstr (shim_last_log, "FATAL ERROR"), "err %u: %s", err, shim_last_log);
    } else if (err >= 64) {
      HEGEL_ASSERT (strstr (shim_last_log, "PTE ERROR"), "err %u: %s", err, shim_last_log);
    }
  }
  free (cmd_q->qbase);
  free (ae4);
}

int main (void)
{
  hegel_run_test_n (test_ae4_status, 1000);
  return 0;
}
