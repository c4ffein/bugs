/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Writing back what ethtool reads must be a no-op: on a running interface,
** `ethtool --set-priv-flags` with the flags `--show-priv-flags` printed
** must succeed and change nothing (and so must repeating the last set).
** Start state as the driver's devtype tables have it: devices with mailbox
** RTR support start in mailbox mode, the others in FIFO mode when they have
** one (mailbox mode otherwise).  Then any sequence of sets on the stopped
** device; after every step, while running:
**   set(get()) == 0 and quirks unchanged; set(last flags) == 0 and unchanged. */
#include "flexcan_eth_harness.h"

static void prop (hegel_testcase *tc)
{
  u32 caps = draw_caps (tc);
  u32 q = caps;
  if ((caps & Q_MB_RTR) || !(caps & Q_FIFO))
    q |= Q_USE_MB;
  static struct eth_fx fx;
  eth_setup (&fx, q, 0);
  const struct ethtool_ops *ops = &flexcan_ethtool_ops;
  int k = hegel_draw_int (tc, 0, 8);
  char buf[96];
  snprintf (buf, sizeof buf, "start quirks=%#x steps=%d", q, k);
  hegel_note (tc, buf);

  u32 last = ops->get_priv_flags (&fx.ndev);
  for (int i = 0; i <= k; i++) {
    if (i > 0) {
      fx.ndev.running = 0;
      last = (u32) hegel_draw_int (tc, 0, 1);
      int r = ops->set_priv_flags (&fx.ndev, last);
      HEGEL_ASSERT (r == 0, "step %d: stopped set(%u) returned %d", i, last, r);
    }
    fx.ndev.running = 1;
    u32 before = fx.priv.devtype_data.quirks;
    u32 cur = ops->get_priv_flags (&fx.ndev);
    int r1 = ops->set_priv_flags (&fx.ndev, cur);
    HEGEL_ASSERT (r1 == 0 && fx.priv.devtype_data.quirks == before,
                  "step %d: running set(get()=%#x) returned %d, quirks %#x -> %#x",
                  i, cur, r1, before, fx.priv.devtype_data.quirks);
    if (i > 0) {
      int r2 = ops->set_priv_flags (&fx.ndev, last);
      HEGEL_ASSERT (r2 == 0 && fx.priv.devtype_data.quirks == before,
                    "step %d: running repeat of set(%u) returned %d, quirks %#x -> %#x",
                    i, last, r2, before, fx.priv.devtype_data.quirks);
    }
  }
}

int main (void)
{
  hegel_run_test_n (prop, 1000);
  return 0;
}
