/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ethtool --set-priv-flags rx-rtr on|off (flexcan_set_priv_flags) picks the
** RX path: mailboxes or the RX FIFO.  Properties, for any device with a
** valid capability set, in any supported current mode, stopped or running:
**   - only FLEXCAN_QUIRK_USE_RX_MAILBOX may change;
**   - stopped: returns 0 and the new mode is one the device supports;
**     rx-rtr on with RTR reception possible in some mode -> get_priv_flags
**     then reports rx-rtr; rx-rtr off on a device with RX mailboxes ->
**     mailbox mode (the driver's documented preference);
**   - running: returns -EBUSY iff the mode would change, and then changes
**     nothing;
**   - get_priv_flags reports rx-rtr exactly when the active path receives
**     RTR frames (FIFO, or mailboxes with mailbox RTR support). */
#include "flexcan_eth_harness.h"

static void prop (hegel_testcase *tc)
{
  u32 caps = draw_caps (tc);
  int start_mb = hegel_draw_bool (tc);
  u32 q0 = caps | (start_mb ? Q_USE_MB : 0);
  hegel_assume (tc, mode_supported (q0));
  int running = hegel_draw_bool (tc);
  u32 flags = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
  if (hegel_draw_bool (tc))
    flags &= 1u;                                    /* the one defined flag */

  char buf[128];
  snprintf (buf, sizeof buf, "quirks=%#x running=%d flags=%#x", q0, running, flags);
  hegel_note (tc, buf);

  static struct eth_fx fx;
  eth_setup (&fx, q0, running);
  const struct ethtool_ops *ops = &flexcan_ethtool_ops;

  /* the stopped outcome, for the running-case comparison */
  static struct eth_fx probe;
  eth_setup (&probe, q0, 0);
  int r0 = ops->set_priv_flags (&probe.ndev, flags);
  u32 q_stopped = probe.priv.devtype_data.quirks;

  int r = ops->set_priv_flags (&fx.ndev, flags);
  u32 q1 = fx.priv.devtype_data.quirks;

  HEGEL_ASSERT ((q1 & ~(u32) Q_USE_MB) == (q0 & ~(u32) Q_USE_MB),
                "quirks other than USE_RX_MAILBOX changed: %#x -> %#x", q0, q1);
  HEGEL_ASSERT (r0 == 0, "stopped device: set_priv_flags returned %d", r0);
  HEGEL_ASSERT (mode_supported (q_stopped), "stopped device switched to an unsupported RX path: %#x",
                q_stopped);
  if ((flags & FLEXCAN_PRIV_FLAGS_RX_RTR) && rtr_possible (caps))
    HEGEL_ASSERT (ops->get_priv_flags (&probe.ndev) & FLEXCAN_PRIV_FLAGS_RX_RTR,
                  "rx-rtr requested and possible, but not active (quirks %#x)", q_stopped);
  if (!(flags & FLEXCAN_PRIV_FLAGS_RX_RTR) && (caps & Q_MB))
    HEGEL_ASSERT (q_stopped & Q_USE_MB, "rx-rtr off on a mailbox device left FIFO mode");

  if (running) {
    if (q_stopped != q0) {
      HEGEL_ASSERT (r == -EBUSY, "running, mode change needed: returned %d", r);
      HEGEL_ASSERT (q1 == q0, "running: quirks changed despite -EBUSY");
    } else {
      HEGEL_ASSERT (r == 0, "running, no mode change: returned %d", r);
      HEGEL_ASSERT (q1 == q0, "running: quirks changed without a mode change");
    }
  } else {
    HEGEL_ASSERT (r == 0 && q1 == q_stopped, "stopped set_priv_flags not deterministic");
  }

  u32 got = ops->get_priv_flags (&fx.ndev);
  int active_rtr = (q1 & Q_USE_MB) ? !!(q1 & Q_MB_RTR) : 1;
  HEGEL_ASSERT (!!(got & FLEXCAN_PRIV_FLAGS_RX_RTR) == active_rtr,
                "get_priv_flags %#x, but the active path %s RTR (quirks %#x)", got,
                active_rtr ? "receives" : "does not receive", q1);
  HEGEL_ASSERT ((got & ~(u32) FLEXCAN_PRIV_FLAGS_RX_RTR) == 0, "undefined flag bits %#x", got);
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
