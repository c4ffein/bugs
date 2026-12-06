/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_set_bittiming() (-> _ctrl on classic cores, _cbt on FD-capable
** cores) for bit timings shaped like can_calc_bittiming()'s output (tseg1
** split prop_seg = tseg1 / 2, phase_seg1 = the rest) within the driver's
** own flexcan_bittiming_const / flexcan_fd_bittiming_const /
** flexcan_fd_data_bittiming_const: CTRL / CBT / FDCBT decode back to the
** same brp, sjw, phase_seg2 and tseg1, sjw stays <= the written
** phase_seg1, unrelated register bits are preserved, mode bits (LPB, LOM,
** SMP, ISOCANFDEN, FDRATE, TDCEN) follow ctrlmode.  See
** shim_core/flexcan_core_bt.h. */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_bt.h"

static void test_bittiming_calc (hegel_testcase *tc) { kh_bt_run (tc, false); }

int main (void)
{
  hegel_run_test_n (test_bittiming_calc, 1000);
  return 0;
}
