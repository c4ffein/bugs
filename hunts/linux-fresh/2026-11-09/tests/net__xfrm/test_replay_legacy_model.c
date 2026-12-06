/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Anti-replay receiver, legacy 32-bit window, w <= 32 (xfrm_replay_check_legacy / xfrm_replay_advance), against a model receiver (RFC 4303
** 3.4.3: accept a sequence number above the window top, or inside the
** window and not yet accepted; never accept one twice).  Genuine traffic
** only: fresh packets up to 2w+3 ahead, late ones up to w+2 behind the
** top, exact duplicates of accepted ones; starts from a fresh SA or from
** a userspace-set state near a 2^32 boundary.  See xr_receiver_property
** in xfrm_replay_harness.h. */
#include "xfrm_replay_harness.h"

static void test_receiver (hegel_testcase *tc)
{
  xr_receiver_property (tc, XFRM_REPLAY_MODE_LEGACY);
}

int main (void)
{
  hegel_run_test_n (test_receiver, 2000);
  return 0;
}
