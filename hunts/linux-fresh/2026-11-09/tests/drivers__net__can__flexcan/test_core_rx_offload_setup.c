/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_rx_offload_setup() on every reachable configuration (devtype x
** ethtool rx-rtr flag x ctrlmode):
**   - mb_size = 8 + (FD ? 64 : 8); mb_count = 16 on NR_MB_16 cores, else
**     every mailbox of that size in the 2x512-byte RAM;
**   - the TX mailbox is the last one, tx_mb == flexcan_get_mb(tx_mb_idx),
**     tx_mask == BIT(tx_mb_idx);
**   - the reserved TX mailbox (errata ERR005829) is MB0 in mailbox mode and
**     MB8 in FIFO mode, distinct from the TX mailbox and outside the RX range;
**   - mailbox mode: 1 <= mb_first <= mb_last < tx_mb_idx, rx_mask is exactly
**     bits mb_first..mb_last; FIFO mode: rx_mask is exactly the FIFO
**     AVAILABLE | OVERFLOW flags and the TX mailbox lies past the FIFO's
**     MB0-7 area;
**   - rx_mask and tx_mask are disjoint; the matching can_rx_offload_add_*
**     is called once, with mailbox_read installed. */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_harness.h"

static void test_rx_offload_setup (hegel_testcase *tc)
{
  struct kh K;
  struct flexcan_priv *priv;
  unsigned int exp_size, exp_count, tx;
  int err;
  char note[160];

  kh_init (tc, &K);
  priv = K.priv;
  err = flexcan_rx_offload_setup (K.dev);
  snprintf (note, sizeof note, "mb_size=%u mb_count=%u tx_mb_idx=%u mb_first=%u mb_last=%u "
            "rx_mask=0x%016llx tx_mask=0x%016llx", priv->mb_size, priv->mb_count,
            priv->tx_mb_idx, priv->offload.mb_first, priv->offload.mb_last,
            (unsigned long long) priv->rx_mask, (unsigned long long) priv->tx_mask);
  hegel_note (tc, note);

  HEGEL_ASSERT (err == 0, "flexcan_rx_offload_setup returned %d", err);
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON reached during setup (%d)", kshim.warns);

  exp_size = sizeof (struct flexcan_mb) + (K.fd ? CANFD_MAX_DLEN : CAN_MAX_DLEN);
  HEGEL_ASSERT (priv->mb_size == exp_size, "mb_size %u, expected %u", priv->mb_size, exp_size);
  exp_count = (K.quirks & FLEXCAN_QUIRK_NR_MB_16) ? 16 : 2 * (512 / exp_size);
  HEGEL_ASSERT (priv->mb_count == exp_count, "mb_count %u, expected %u", priv->mb_count,
                exp_count);
  HEGEL_ASSERT (priv->mb_count <= 64, "mb_count %u > 64", priv->mb_count);

  tx = priv->tx_mb_idx;
  HEGEL_ASSERT (tx == (unsigned) priv->mb_count - 1u, "tx_mb_idx %u, mb_count %u", tx,
                priv->mb_count);
  HEGEL_ASSERT (priv->tx_mb != NULL, "tx_mb is NULL");
  HEGEL_ASSERT (priv->tx_mb_reserved != NULL, "tx_mb_reserved is NULL");
  HEGEL_ASSERT (priv->tx_mb == flexcan_get_mb (priv, (u8) tx), "tx_mb is not mailbox %u", tx);
  HEGEL_ASSERT (priv->tx_mask == BIT_ULL (tx), "tx_mask 0x%llx != BIT(%u)",
                (unsigned long long) priv->tx_mask, tx);
  HEGEL_ASSERT (priv->tx_mb != priv->tx_mb_reserved, "TX mailbox is the reserved mailbox");

  if (K.use_mb) {
    unsigned int f = priv->offload.mb_first, l = priv->offload.mb_last;

    HEGEL_ASSERT (priv->tx_mb_reserved == flexcan_get_mb (priv, 0),
                  "reserved TX mailbox is not MB0 in mailbox mode");
    HEGEL_ASSERT (f >= 1 && f <= l && l < tx,
                  "RX range %u..%u does not sit strictly between MB0 and TX MB %u", f, l, tx);
    for (unsigned int b = 0; b < 64; b++) {
      bool want = b >= f && b <= l;

      HEGEL_ASSERT (!!(priv->rx_mask & BIT_ULL (b)) == want,
                    "rx_mask bit %u is %d, RX range %u..%u", b,
                    !!(priv->rx_mask & BIT_ULL (b)), f, l);
    }
    HEGEL_ASSERT (kshim.n_add_ts == 1 && kshim.n_add_fifo == 0,
                  "add_timestamp x%d, add_fifo x%d", kshim.n_add_ts, kshim.n_add_fifo);
  } else {
    HEGEL_ASSERT (priv->tx_mb_reserved == flexcan_get_mb (priv, FLEXCAN_TX_MB_RESERVED_RX_FIFO),
                  "reserved TX mailbox is not MB8 in FIFO mode");
    HEGEL_ASSERT (priv->rx_mask == (FLEXCAN_IFLAG_RX_FIFO_OVERFLOW |
                                    FLEXCAN_IFLAG_RX_FIFO_AVAILABLE),
                  "FIFO rx_mask 0x%llx", (unsigned long long) priv->rx_mask);
    HEGEL_ASSERT (tx > FLEXCAN_TX_MB_RESERVED_RX_FIFO,
                  "TX mailbox %u inside the RX FIFO area / on the reserved MB8", tx);
    HEGEL_ASSERT (kshim.n_add_fifo == 1 && kshim.n_add_ts == 0,
                  "add_fifo x%d, add_timestamp x%d", kshim.n_add_fifo, kshim.n_add_ts);
  }
  HEGEL_ASSERT ((priv->rx_mask & priv->tx_mask) == 0, "rx_mask & tx_mask = 0x%llx",
                (unsigned long long) (priv->rx_mask & priv->tx_mask));
  HEGEL_ASSERT (priv->offload.mailbox_read == flexcan_mailbox_read, "mailbox_read not set");
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON reached (%d)", kshim.warns);
}

int main (void)
{
  hegel_run_test_n (test_rx_offload_setup, 500);
  return 0;
}
