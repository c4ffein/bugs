/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_set_bittiming_cbt() with CAN-FD on and loopback off enables the
** transmitter delay compensation with TDCOFF = ((phase_seg1 - 1) + prop_seg
** + 2) * brp of the data bit timing, i.e. the data-phase sample point in
** CAN clock cycles.  FDCTRL[TDCOFF] is 5 bits (0..31), but the data bit
** timing constants allow tseg1 up to 39 and brp up to 1024, so the sample
** point often exceeds 31 cycles (e.g. a 40 or 80 MHz CAN clock at a 1
** Mbit/s data rate).  Property, for can_calc_bittiming-shaped data
** timings: when the offset fits, TDCOFF holds it exactly; when it does not,
** the driver must not leave TDC enabled with a wrapped-around (mod 32)
** offset — it may disable TDC or saturate at 31.  Expected red? if
** FIELD_PREP silently truncates. */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_bt.h"

static void test_tdcoff (hegel_testcase *tc)
{
  struct kh K;
  struct flexcan_priv *priv;
  struct kh_bt nb = { 0 }, db = { 0 };
  u32 fdctrl, got, expected;
  bool tdcen;

  kh_init_ex (tc, &K, KH_WANT_FD);
  priv = K.priv;
  priv->can.ctrlmode &= ~CAN_CTRLMODE_LOOPBACK;
  HEGEL_ASSERT (K.fd && K.fd_capable, "KH_WANT_FD gave a non-FD configuration");
  kh_bt_draw (tc, priv->can.bittiming_const, false, &nb, &priv->can.bittiming, "nominal");
  kh_bt_draw (tc, priv->can.fd.data_bittiming_const, false, &db, &priv->can.fd.data_bittiming,
              "data");

  kh_log_reset ();
  flexcan_set_bittiming (K.dev);
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON reached (%d)", kshim.warns);

  fdctrl = kh_hw_get (&K.regs->fdctrl);
  got = FIELD_GET (FLEXCAN_FDCTRL_TDCOFF, fdctrl);
  tdcen = fdctrl & FLEXCAN_FDCTRL_TDCEN;
  expected = (db.tseg1 + 1) * db.brp;  /* (phase_seg1 - 1) + prop_seg + 2, times brp */

  if (expected <= 31)
    HEGEL_ASSERT (tdcen && got == expected, "TDCEN=%d TDCOFF=%u, expected TDC on with %u",
                  tdcen, (unsigned) got, (unsigned) expected);
  else
    HEGEL_ASSERT (!tdcen || got == 31,
                  "data sample point %u cycles (tseg1 %u, brp %u) > 31: TDC left enabled with "
                  "TDCOFF=%u (wrapped)", (unsigned) expected, (unsigned) db.tseg1,
                  (unsigned) db.brp, (unsigned) got);
}

int main (void)
{
  hegel_run_test_n (test_tdcoff, 500);
  return 0;
}
