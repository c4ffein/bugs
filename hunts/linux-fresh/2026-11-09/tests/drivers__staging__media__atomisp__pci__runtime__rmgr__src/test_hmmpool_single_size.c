/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hmm_buffer_pool, used exactly as sh_css.c does: one buffer size
** (sizeof(struct sh_css_hmm_buffer)) and at most 32 buffers in flight, the
** pool's own capacity.  Model / invariant test: no leak, no aliasing, every
** handle refcounted once, everything freed by ia_css_rmgr_uninit.
** Expected green: it is the baseline the other hmm-pool tests diverge from. */
#include "rmgr_harness.h"

static void test_single_size (hegel_testcase *tc)
{
  hmm_pool_model (tc, 32, 1);
}

int main (void)
{
  hegel_run_test_n (test_single_size, 1000);
  return 0;
}
