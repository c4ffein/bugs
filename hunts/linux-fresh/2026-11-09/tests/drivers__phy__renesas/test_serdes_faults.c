/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** r8a779f0-ether-serdes.c: init / power_on when the hardware does not
** answer every poll (each poll fails with a drawn probability).
**
** Properties:
**   - init returns non-zero iff one of its polls timed out, and
**     dd->initialized is set iff it returned 0; a later init after a
**     failure redoes the reset and bring-up;
**   - power_on: the link-up wait is retried (3 attempts): power_on returns
**     0 iff no other poll failed and the last link-up attempt succeeded;
**     never more than 3 link-up attempts;
**   - every MMIO access stays inside the three windows (checked by the
**     shim) for any channel, submode and speed.
*/
#include "hegel_c.h"
#include "r8a779f0-ether-serdes.c"
#include "serdes_setup.h"

static void test_faults (hegel_testcase * tc)
{
  struct r8a779f0_eth_serdes_drv_data * dd = sd_setup (tc);
  int ci = hegel_draw_int (tc, 0, R8A779F0_ETH_SERDES_NUM - 1);
  struct r8a779f0_eth_serdes_channel * ch = &dd->channel[ci];
  int sub = HEGEL_DRAW_BOOL () ? PHY_INTERFACE_MODE_SGMII : PHY_INTERFACE_MODE_USXGMII;
  ch->phy->ops->set_mode (ch->phy, PHY_MODE_ETHERNET, sub);
  ch->phy->ops->set_speed (ch->phy, HEGEL_DRAW_BOOL () ? 1000 : 100);

  int attempts = hegel_draw_int (tc, 1, 3);
  int r = -1;
  for (int a = 0; a < attempts && r != 0; a++) {
    sd_fail_pct = hegel_draw_int (tc, 0, 3) * 5;     /* 0, 5, 10, 15 % */
    sd_reset_polls ();
    int resets0 = sd_rstc.reset_calls;
    r = ch->phy->ops->init (ch->phy);
    char note[96];
    snprintf (note, sizeof note, "init attempt %d: ret=%d failed_polls=%d", a, r,
              sd_nonlink_failed);
    hegel_note (tc, note);
    HEGEL_ASSERT ((r != 0) == (sd_nonlink_failed > 0), "init returned %d with %d failed polls",
                  r, sd_nonlink_failed);
    HEGEL_ASSERT (dd->initialized == (r == 0), "initialized=%d after init returned %d",
                  dd->initialized, r);
    HEGEL_ASSERT (sd_rstc.reset_calls == resets0 + 1, "init did not reset the block");
  }
  hegel_assume (tc, r == 0);

  sd_fail_pct = hegel_draw_int (tc, 0, 4) * 15;      /* up to 60 %: exercise the retries */
  sd_reset_polls ();
  r = ch->phy->ops->power_on (ch->phy);
  char note[96];
  snprintf (note, sizeof note, "power_on=%d other_failed=%d link_polls=%d last_ok=%d", r,
            sd_nonlink_failed, sd_link_polls, sd_link_last_ok);
  hegel_note (tc, note);
  HEGEL_ASSERT (sd_link_polls <= R8A779F0_ETH_SERDES_NUM_RETRY_LINKUP, "%d link-up attempts",
                sd_link_polls);
  bool want_ok = sd_nonlink_failed == 0 && sd_link_polls > 0 && sd_link_last_ok;
  HEGEL_ASSERT ((r == 0) == want_ok, "power_on returned %d (other failures %d, link %d/%d)", r,
                sd_nonlink_failed, sd_link_last_ok, sd_link_polls);
}

int main (void)
{
  hegel_run_test_n (test_faults, 1000);
  return 0;
}
