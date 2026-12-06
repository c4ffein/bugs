/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** r8a779f0-ether-serdes.c: set_mode / xlate contracts, and what an
** accepted mode promises.
**
** Run 1 (contract): set_mode(mode, submode) returns -EOPNOTSUPP unless
** mode is PHY_MODE_ETHERNET and submode is GMII, SGMII or USXGMII, and
** changes phy_interface only when it returns 0.  xlate: args[0] < 3 gives
** that channel's PHY, anything else -ENODEV.
**
** Run 2 (consistency): once set_mode accepted a submode, and the hardware
** answers every poll, phy_init + set_speed + phy_power_on succeed.  The
** setting / speed switches in power_on handle SGMII and USXGMII only and
** return -EOPNOTSUPP for anything else, so a submode set_mode accepts
** (GMII) can never be powered on.
*/
#include "hegel_c.h"
#include "r8a779f0-ether-serdes.c"
#include "serdes_setup.h"

static void test_contract (hegel_testcase * tc)
{
  struct r8a779f0_eth_serdes_drv_data * dd = sd_setup (tc);
  int ci = hegel_draw_int (tc, 0, R8A779F0_ETH_SERDES_NUM - 1);
  struct r8a779f0_eth_serdes_channel * ch = &dd->channel[ci];
  int n = hegel_draw_int (tc, 1, 6);
  for (int k = 0; k < n; k++) {
    int mode = hegel_draw_int (tc, 0, PHY_MODE_MAX_SIM);
    if (HEGEL_DRAW_BOOL ()) mode = PHY_MODE_ETHERNET;
    int sub = hegel_draw_int (tc, -3, PHY_INTERFACE_MODE_MAX + 3);
    phy_interface_t before = ch->phy_interface;
    int r = ch->phy->ops->set_mode (ch->phy, (enum phy_mode) mode, sub);
    bool ok = mode == PHY_MODE_ETHERNET &&
              (sub == PHY_INTERFACE_MODE_GMII || sub == PHY_INTERFACE_MODE_SGMII ||
               sub == PHY_INTERFACE_MODE_USXGMII);
    HEGEL_ASSERT (r == (ok ? 0 : -EOPNOTSUPP), "set_mode(%d, %d) returned %d", mode, sub, r);
    HEGEL_ASSERT ((int) ch->phy_interface == (ok ? sub : (int) before),
                  "phy_interface %d after set_mode(%d, %d) -> %d", ch->phy_interface, mode,
                  sub, r);
  }
  struct of_phandle_args a;
  memset (&a, 0, sizeof a);
  a.args_count = 1;
  a.args[0] = HEGEL_DRAW_BOOL () ? (u32) hegel_draw_int (tc, 0, 4)
                                 : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  struct phy * p = sd_pdev.dev.xlate (&sd_pdev.dev, &a);
  if (a.args[0] < R8A779F0_ETH_SERDES_NUM)
    HEGEL_ASSERT (p == dd->channel[a.args[0]].phy, "xlate(%u) wrong PHY", a.args[0]);
  else
    HEGEL_ASSERT (IS_ERR (p) && PTR_ERR (p) == -ENODEV, "xlate(%u) accepted", a.args[0]);
}

static void test_accept_implies_power_on (hegel_testcase * tc)
{
  struct r8a779f0_eth_serdes_drv_data * dd = sd_setup (tc);
  int ci = hegel_draw_int (tc, 0, R8A779F0_ETH_SERDES_NUM - 1);
  struct r8a779f0_eth_serdes_channel * ch = &dd->channel[ci];
  int sub = sd_accepted[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (sd_accepted) - 1)];
  static const int speeds[] = { 10, 100, 1000, 2500, 5000, 10000 };
  int speed = speeds[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (speeds) - 1)];
  char note[96];
  snprintf (note, sizeof note, "channel %d submode %d speed %d", ci, sub, speed);
  hegel_note (tc, note);

  int r = ch->phy->ops->init (ch->phy);
  HEGEL_ASSERT (r == 0, "init returned %d", r);
  r = ch->phy->ops->set_mode (ch->phy, PHY_MODE_ETHERNET, sub);
  HEGEL_ASSERT (r == 0, "set_mode returned %d", r);
  r = ch->phy->ops->set_speed (ch->phy, speed);
  HEGEL_ASSERT (r == 0, "set_speed returned %d", r);
  r = ch->phy->ops->power_on (ch->phy);
  HEGEL_ASSERT (r == 0, "power_on returned %d for a submode (%d) set_mode accepted", r, sub);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_contract, 500);
  rc |= hegel_run_test_result_n (test_accept_implies_power_on, 200);
  return rc;
}
