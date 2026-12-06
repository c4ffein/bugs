/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hmm_buffer_pool with several buffer sizes and few (<= 8) buffers in
** flight.  rmgr_pop_handle() only reuses an entry of exactly the requested
** size and nothing ever evicts a pooled entry of another size, so stale
** sizes accumulate until the 32-slot pool is full and the next release hits
** assert(success) in rmgr_push_handle().  The property: every acquire gets a
** buffer of the requested size, and release never BUGs or leaks, for any
** mix of sizes.  The in-tree caller uses one size only, so this is the API
** contract (ia_css_rmgr_vbuf.h) rather than a reachable driver path.
** Expected red? (pool exhaustion with >= 5 distinct sizes). */
#include "rmgr_harness.h"

static void test_multisize (hegel_testcase *tc)
{
  hmm_pool_model (tc, 8, 8);
}

int main (void)
{
  hegel_run_test_n (test_multisize, 1000);
  return 0;
}
