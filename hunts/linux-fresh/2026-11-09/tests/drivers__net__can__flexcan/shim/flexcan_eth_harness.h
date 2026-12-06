/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/net/can/flexcan/flexcan-ethtool.c (and flexcan.h's
** inline predicates): includes the kernel file, so its static ethtool
** callbacks are reachable, and builds a net_device + flexcan_priv pair.
** Include exactly once, first, in each test_ethtool_*.c. */
#ifndef FLEXCAN_ETH_HARNESS_H
#define FLEXCAN_ETH_HARNESS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hegel_c.h"

#include "flexcan-ethtool.c"

#define Q_MB      FLEXCAN_QUIRK_SUPPORT_RX_MAILBOX
#define Q_MB_RTR  FLEXCAN_QUIRK_SUPPORT_RX_MAILBOX_RTR
#define Q_FIFO    FLEXCAN_QUIRK_SUPPORT_RX_FIFO
#define Q_USE_MB  FLEXCAN_QUIRK_USE_RX_MAILBOX
/* every quirk bit flexcan.h defines: BIT(1)..BIT(18) */
#define Q_ALL     (((u32) 1 << 19) - 2u)

struct eth_fx {
  struct net_device ndev;
  struct flexcan_priv priv;
};

/* The RX capabilities a real device can have: at least one RX path, and
** mailbox RTR support only on top of mailbox support (as in every
** flexcan_devtype_data table).  Other quirk bits are arbitrary. */
static u32 draw_caps (hegel_testcase *tc)
{
  u32 q = (u32) hegel_draw_i64 (tc, 0, Q_ALL) & Q_ALL;
  q &= ~(u32) (Q_MB | Q_MB_RTR | Q_FIFO | Q_USE_MB);
  int kind = hegel_draw_int (tc, 0, 4);
  switch (kind) {
  case 0: q |= Q_FIFO; break;                       /* FIFO only */
  case 1: q |= Q_MB; break;                         /* mailbox, no RTR */
  case 2: q |= Q_MB | Q_MB_RTR; break;              /* mailbox with RTR */
  case 3: q |= Q_MB | Q_FIFO; break;                /* both, mailbox without RTR */
  default: q |= Q_MB | Q_MB_RTR | Q_FIFO; break;    /* all */
  }
  return q;
}

/* The RX path the device can currently use: USE_RX_MAILBOX only with
** mailbox support, FIFO only with FIFO support. */
static int mode_supported (u32 q)
{
  return (q & Q_USE_MB) ? !!(q & Q_MB) : !!(q & Q_FIFO);
}

/* Can the device receive RTR frames in some supported mode? */
static int rtr_possible (u32 q)
{
  return (q & Q_FIFO) || ((q & Q_MB) && (q & Q_MB_RTR));
}

static void eth_setup (struct eth_fx *fx, u32 quirks, int running)
{
  memset (fx, 0, sizeof *fx);
  fx->ndev.priv_area = &fx->priv;
  fx->ndev.running = running;
  fx->priv.devtype_data.quirks = quirks;
  fx->priv.offload.dev = &fx->ndev;
  shim_netdev_infos = 0;
}

#endif /* FLEXCAN_ETH_HARNESS_H */
