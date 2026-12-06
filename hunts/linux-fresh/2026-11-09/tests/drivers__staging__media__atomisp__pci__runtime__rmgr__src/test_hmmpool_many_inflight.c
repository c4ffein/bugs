/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hmm_buffer_pool with one buffer size but more than 32 buffers in flight.
**
** sh_css.c keeps an acquired vbuf in hmm_buffer_record[] while the buffer is
** queued; that table has MAX_HMM_BUFFER_NUM = SH_CSS_MAX_NUM_QUEUES *
** (IA_CSS_NUM_ELEMS_SP2HOST_BUFFER_QUEUE + 2) = 8 * 21 = 168 slots, while
** hmm_buffer_pool recycles into only .size = 32 slots.  When more than 32
** in-flight buffers are released, rmgr_push_handle() finds no free pool slot
** and reaches assert(success), i.e. BUG().  The property: releasing any
** acquired buffer is always safe and leaks nothing, whatever the number in
** flight (up to the 168 records sh_css.c can hold).
** Expected red? if >32 releases in a row are reachable in the driver. */
#include "rmgr_harness.h"

static void test_many_inflight (hegel_testcase *tc)
{
  hmm_pool_model (tc, 168, 1);
}

int main (void)
{
  hegel_run_test_n (test_many_inflight, 1000);
  return 0;
}
