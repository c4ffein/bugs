/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Same property as test_core_bittiming_calc.c, for every bit timing the CAN
** core accepts from user space (ip link ... prop-seg P phase-seg1 S1
** phase-seg2 S2 sjw J tq T): can_fixup_bittiming() only bounds the sum
** prop_seg + phase_seg1, so any split of tseg1 with phase_seg1 >= sjw >= 1
** (prop_seg may be 0) is valid input.  The registers must still encode the
** same tseg1: CTRL's PROPSEG / PSEG1 are 3 bits each (1..8), CBT's
** EPROPSEG 6 bits (1..64) and EPSEG1 5 bits (1..32), FDCBT's FPROPSEG 5
** bits (0..31) and FPSEG1 3 bits (1..8); the driver rebalances only an
** oversized phase_seg1 (CBT / FDCBT), never an oversized or zero prop_seg,
** and not at all on the CTRL path.  Expected red if FIELD_PREP / the
** CTRL macros silently truncate. */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_bt.h"

static void test_bittiming_manual (hegel_testcase *tc) { kh_bt_run (tc, true); }

int main (void)
{
  hegel_run_test_n (test_bittiming_manual, 1000);
  return 0;
}
