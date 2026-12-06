/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Anti-replay receiver, bitmap mode without ESN (xfrm_replay_check_bmp / _advance_bmp), against a model receiver (RFC 4303
** 3.4.3: accept a sequence number above the window top, or inside the
** window and not yet accepted; never accept one twice).  Genuine traffic
** only: fresh packets up to 2w+3 ahead, late ones up to w+2 behind the
** top, exact duplicates of accepted ones; starts from a fresh SA or from
** a userspace-set state near a 2^32 boundary.  See xr_receiver_property
** in xfrm_replay_harness.h.
**
** Suspected red (from reading): with top 0 the advance uses
** pos = (0 - 1) % w = 0xFFFFFFFF % w, which differs from w - 1 when w is not a
** power of two, so the first packet's bit lands where a later check
** does not look: one duplicate of the first packet is accepted. */
#include "xfrm_replay_harness.h"

static void test_receiver (hegel_testcase *tc)
{
  xr_receiver_property (tc, XFRM_REPLAY_MODE_BMP);
}

int main (void)
{
  hegel_run_test_n (test_receiver, 2000);
  return 0;
}
