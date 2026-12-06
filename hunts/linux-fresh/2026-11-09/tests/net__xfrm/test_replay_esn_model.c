/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Anti-replay receiver, ESN mode (64-bit sequence numbers, xfrm_replay_check_esn / _recheck_esn / _advance_esn / xfrm_replay_seqhi), against a model receiver (RFC 4303
** 3.4.3: accept a sequence number above the window top, or inside the
** window and not yet accepted; never accept one twice).  Genuine traffic
** only: fresh packets up to 2w+3 ahead, late ones up to w+2 behind the
** top, exact duplicates of accepted ones; starts from a fresh SA or from
** a userspace-set state near a 2^32 boundary.  See xr_receiver_property
** in xfrm_replay_harness.h.
**
** Suspected red (from reading): the bitmap position of a sequence number
** is computed as ((low32 - 1) mod 2^32) mod w.  When w does not divide
** 2^32 (w not a power of two) that mapping jumps between low32 = 0 and
** low32 = 1, i.e. at the start of every 2^32 subspace and for the very
** first packet of a fresh SA (top 0): the bit set for a packet is not the
** bit later checked for it, so a duplicate inside the window can be
** accepted (or a fresh packet refused). */
#include "xfrm_replay_harness.h"

static void test_receiver (hegel_testcase *tc)
{
  xr_receiver_property (tc, XFRM_REPLAY_MODE_ESN);
}

int main (void)
{
  hegel_run_test_n (test_receiver, 2000);
  return 0;
}
