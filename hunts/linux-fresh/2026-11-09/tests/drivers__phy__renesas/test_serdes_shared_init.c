/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** r8a779f0-ether-serdes.c: the three channels share one hardware block and
** one dd->initialized flag.
**
** The test plays the PHY core for three independent consumers (one per
** channel, as the Ethernet switch driver uses them): ->init on a channel
** that is not initialized, ->exit on one that is, ->power_on on an
** initialized one (all polls answer).
**
** Model / property: the shared block is reset (reset_control_reset, and
** the common bring-up sequence) only when no OTHER channel is initialized
** at that moment — resetting it under a channel that is up and powered
** would take that link down.  r8a779f0_eth_serdes_exit() clears the shared
** dd->initialized flag whichever channel exits, so the next init of any
** channel resets the block while its siblings are still initialized.
** Also: every init/exit/power_on returns 0 here.
*/
#include "hegel_c.h"
#include "r8a779f0-ether-serdes.c"
#include "serdes_setup.h"

static void test_shared (hegel_testcase * tc)
{
  struct r8a779f0_eth_serdes_drv_data * dd = sd_setup (tc);
  bool inited[R8A779F0_ETH_SERDES_NUM] = { 0 }, powered[R8A779F0_ETH_SERDES_NUM] = { 0 };
  for (int i = 0; i < R8A779F0_ETH_SERDES_NUM; i++) {
    struct r8a779f0_eth_serdes_channel * ch = &dd->channel[i];
    int r = ch->phy->ops->set_mode (ch->phy, PHY_MODE_ETHERNET,
                                    HEGEL_DRAW_BOOL () ? PHY_INTERFACE_MODE_SGMII
                                                       : PHY_INTERFACE_MODE_USXGMII);
    HEGEL_ASSERT (r == 0, "set_mode failed");
    ch->phy->ops->set_speed (ch->phy, 1000);
  }
  int n = hegel_draw_int (tc, 1, 20);
  static const char * names[] = { "init", "exit", "power_on" };
  for (int k = 0; k < n; k++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int ci = hegel_draw_int (tc, 0, R8A779F0_ETH_SERDES_NUM - 1);
    int op = hegel_draw_int (tc, 0, 2);
    hegel_stop_span (tc, 0);
    if (op == 0 && inited[ci]) continue;
    if (op == 1 && !inited[ci]) continue;
    if (op == 2 && (!inited[ci] || powered[ci])) continue;
    struct phy * p = dd->channel[ci].phy;
    int others_up = 0;
    for (int i = 0; i < R8A779F0_ETH_SERDES_NUM; i++) if (i != ci && inited[i]) others_up++;
    int resets0 = sd_rstc.reset_calls;
    char note[96];
    snprintf (note, sizeof note, "op %d: %s(channel %d), %d other channel(s) up", k, names[op],
              ci, others_up);
    hegel_note (tc, note);
    int r = op == 0 ? p->ops->init (p) : op == 1 ? p->ops->exit (p) : p->ops->power_on (p);
    HEGEL_ASSERT (r == 0, "%s(channel %d) returned %d", names[op], ci, r);
    if (op == 0) {
      inited[ci] = true;
      if (sd_rstc.reset_calls != resets0)
        HEGEL_ASSERT (others_up == 0,
                      "init of channel %d reset the shared SERDES block while %d other "
                      "channel(s) were initialized", ci, others_up);
    }
    if (op == 1) { inited[ci] = false; powered[ci] = false; }
    if (op == 2) powered[ci] = true;
  }
}

int main (void)
{
  hegel_run_test_n (test_shared, 500);
  return 0;
}
