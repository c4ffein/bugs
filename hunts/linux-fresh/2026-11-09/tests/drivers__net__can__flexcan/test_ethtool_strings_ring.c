/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The ethtool core sizes the get_strings buffer from get_sset_count:
** count * ETH_GSTRING_LEN bytes.  Properties:
**   - for ETH_SS_PRIV_FLAGS: count >= 1, get_strings writes inside an
**     exact-size buffer (ASan) and every string is NUL-terminated, nonempty;
**   - every bit get_priv_flags can return names one of those strings
**     (flags < 1 << count), whatever the quirks;
**   - for any other string set: get_sset_count = -EOPNOTSUPP and
**     get_strings writes nothing;
**   - get_ringparam: tx_pending 1 <= tx_max_pending = mb_count; in mailbox
**     mode rx_pending is the RX mailbox range length, in FIFO mode the FIFO
**     depth 6; rx_pending <= rx_max_pending when the RX range lies in
**     0..mb_count-1. */
#include "flexcan_eth_harness.h"

static void prop (hegel_testcase *tc)
{
  static struct eth_fx fx;
  u32 q = (u32) hegel_draw_i64 (tc, 0, Q_ALL) & Q_ALL;
  eth_setup (&fx, q, hegel_draw_bool (tc));
  const struct ethtool_ops *ops = &flexcan_ethtool_ops;

  int n = ops->get_sset_count (&fx.ndev, ETH_SS_PRIV_FLAGS);
  HEGEL_ASSERT (n >= 1 && n <= 32, "priv-flags count %d", n);
  u8 *data = malloc ((size_t) n * ETH_GSTRING_LEN);
  HEGEL_ASSERT (data != NULL, "malloc");
  memset (data, 0x7f, (size_t) n * ETH_GSTRING_LEN);
  ops->get_strings (&fx.ndev, ETH_SS_PRIV_FLAGS, data);
  for (int i = 0; i < n; i++) {
    const u8 *s = data + (size_t) i * ETH_GSTRING_LEN;
    HEGEL_ASSERT (memchr (s, 0, ETH_GSTRING_LEN) != NULL, "string %d not NUL-terminated", i);
    HEGEL_ASSERT (s[0] != 0, "string %d empty", i);
  }
  free (data);

  u32 f = ops->get_priv_flags (&fx.ndev);
  HEGEL_ASSERT (n >= 32 || (f >> n) == 0, "get_priv_flags %#x has bits beyond the %d named", f, n);

  int other = hegel_draw_int (tc, 0, 40);
  hegel_assume (tc, other != ETH_SS_PRIV_FLAGS);
  HEGEL_ASSERT (ops->get_sset_count (&fx.ndev, other) == -EOPNOTSUPP,
                "sset %d count %d", other, ops->get_sset_count (&fx.ndev, other));
  u8 guard[64];
  memset (guard, 0x3c, sizeof guard);
  ops->get_strings (&fx.ndev, (u32) other, guard);
  for (int i = 0; i < (int) sizeof guard; i++)
    HEGEL_ASSERT (guard[i] == 0x3c, "get_strings(sset %d) wrote byte %d", other, i);

  int mb_count = hegel_draw_int (tc, 1, 64);
  fx.priv.mb_count = (u8) mb_count;
  int first = hegel_draw_int (tc, 0, mb_count - 1);
  int last = hegel_draw_int (tc, first, mb_count - 1);
  fx.priv.offload.mb_first = (unsigned) first;
  fx.priv.offload.mb_last = (unsigned) last;
  struct ethtool_ringparam ring;
  struct kernel_ethtool_ringparam kring;
  memset (&ring, 0, sizeof ring);
  memset (&kring, 0, sizeof kring);
  ops->get_ringparam (&fx.ndev, &ring, &kring, NULL);
  HEGEL_ASSERT (ring.tx_max_pending == (u32) mb_count && ring.rx_max_pending == (u32) mb_count,
                "max pending rx %u tx %u, mb_count %d", ring.rx_max_pending, ring.tx_max_pending,
                mb_count);
  HEGEL_ASSERT (ring.tx_pending == 1, "tx_pending %u", ring.tx_pending);
  if (q & Q_USE_MB) {
    HEGEL_ASSERT (ring.rx_pending == (u32) (last - first + 1), "rx_pending %u for mailboxes %d..%d",
                  ring.rx_pending, first, last);
    HEGEL_ASSERT (ring.rx_pending <= ring.rx_max_pending, "rx_pending %u > max %u",
                  ring.rx_pending, ring.rx_max_pending);
  } else {
    HEGEL_ASSERT (ring.rx_pending == 6, "FIFO rx_pending %u", ring.rx_pending);
  }
}

int main (void)
{
  hegel_run_test_n (prop, 500);
  return 0;
}
