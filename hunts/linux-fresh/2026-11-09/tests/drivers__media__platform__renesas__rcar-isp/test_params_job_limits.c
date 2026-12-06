/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Params buffer path end to end: risp_io_params_buffer_prepare() (buf_prepare
** of the params node) turns the RPP's register writes into a ConfigDMA
** buffer whose header word 0 is the pair count; risp_core_job_prepare()
** (run from buf_queue once every node has a buffer) re-checks that count
** before handing the buffer to the VSP-X.
**
** Properties, for any number of RPP writes that stays inside the buffer
** (n <= 2047, so the overflow checked by test_conf_dma_bounds is not hit):
**  1. buf_prepare succeeds and the header says n pairs, word 1 zero;
**  2. a params buffer buf_prepare accepted is accepted by job_prepare: the
**     four queued buffers form one job and none is completed with an error
**     (the two limits must agree: 16-byte pairs in one, 8-byte in the other);
**  3. if job_prepare does reject the job, it does not leave the rejected
**     params buffer at the head of its queue, where every later job would
**     hit it again while one input buffer is errored per attempt. */
#include "risp_harness.h"

static void test_params_job_limits (hegel_testcase *tc)
{
  fx_reset_globals ();
  if (HEGEL_DRAW_BOOL ())
    fx_params_n = (unsigned int) HEGEL_DRAW_INT (0, 40);
  else
    fx_params_n = (unsigned int) HEGEL_DRAW_INT (0, 2047);
  shim_rpp_params_hook = fx_params_hook;

  struct rcar_isp_core *core = fx_core_new ();
  struct risp_buffer *b[RISP_CORE_NUM_PADS];
  for (unsigned int p = 0; p < RISP_CORE_NUM_PADS; p++)
    b[p] = fx_buf_new (core, p);

  char note[64];
  snprintf (note, sizeof (note), "rpp writes=%u", fx_params_n);
  hegel_note (tc, note);

  for (unsigned int p = 0; p < RISP_CORE_NUM_PADS; p++) {
    int ret = fx_buf_prepare (b[p]);
    HEGEL_ASSERT (ret == 0, "buf_prepare of pad %u failed: %d", p, ret);
  }
  u32 *hdr = b[RISP_CORE_PARAMS]->vsp_buffer.cpu_addr;
  HEGEL_ASSERT (hdr[0] == fx_params_n, "header pairs %u != %u writes", hdr[0], fx_params_n);
  HEGEL_ASSERT (hdr[1] == 0, "header word 1 = %u", hdr[1]);

  /* Queue in a drawn order; the last one queued triggers the job. */
  unsigned int order[RISP_CORE_NUM_PADS] = { 0, 1, 2, 3 };
  for (unsigned int i = RISP_CORE_NUM_PADS - 1; i > 0; i--) {
    unsigned int j = (unsigned int) HEGEL_DRAW_INT (0, (int) i);
    unsigned int t = order[i]; order[i] = order[j]; order[j] = t;
  }
  for (unsigned int i = 0; i < RISP_CORE_NUM_PADS; i++)
    fx_buf_queue (b[order[i]]);

  unsigned int errored = 0;
  for (unsigned int p = 0; p < RISP_CORE_NUM_PADS; p++)
    errored += b[p]->vb.vb2_buf.done_count;

  if (errored) {
    /* Property 3 first: it says what happens to the stream after this. */
    struct rcar_isp_core_io *pio = &core->io[RISP_CORE_PARAMS];
    struct risp_buffer *head = list_first_entry_or_null (&pio->buffers, struct risp_buffer, list);
    HEGEL_ASSERT (head != b[RISP_CORE_PARAMS],
                  "job_prepare rejected the job (%u buffers errored) but left the rejected "
                  "params buffer (%u pairs) queued at the head: the stream is stuck",
                  errored, hdr[0]);
  }
  HEGEL_ASSERT (errored == 0,
                "params buffer with %u pairs passed buf_prepare but job_prepare errored %u "
                "buffers", fx_params_n, errored);
  HEGEL_ASSERT (fx_jobs_queued (core) == 1, "expected one prepared job, have %u",
                fx_jobs_queued (core));
  for (unsigned int p = 0; p < RISP_CORE_NUM_PADS; p++)
    HEGEL_ASSERT (list_empty (&core->io[p].buffers), "pad %u queue not consumed", p);

  /* The job describes the VSP-X work: ConfigDMA only above 16 pairs. */
  struct rcar_isp_job *job = list_first_entry_or_null (&core->risp_jobs, struct rcar_isp_job,
                                                       job_queue);
  if (job) {
    if (fx_params_n <= 16)
      HEGEL_ASSERT (job->vspx_job.config.pairs == 0, "<=16 pairs must use MMIO");
    else
      HEGEL_ASSERT (job->vspx_job.config.pairs == fx_params_n, "ConfigDMA pairs %u != %u",
                    job->vspx_job.config.pairs, fx_params_n);
    for (unsigned int p = 0; p < RISP_CORE_NUM_PADS; p++)
      HEGEL_ASSERT (job->buffers[p] == b[p], "job slot %u holds the wrong buffer", p);
  }
}

int main (void)
{
  hegel_run_test_n (test_params_job_limits, 500);
  return 0;
}
