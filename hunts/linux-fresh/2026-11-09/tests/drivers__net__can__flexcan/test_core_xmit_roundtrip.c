/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_start_xmit() then flexcan_mailbox_read() as a round trip, on every
** reachable configuration (listen-only excluded: the core drops those).
** A drawn valid frame (SFF/EFF id, RTR on classic frames, any length the CAN
** core accepts: 0..8, or 0..64 for an FD frame on an FD interface, BRS, all
** payload bytes drawn) is transmitted; the TX mailbox image is copied into an
** RX mailbox (FIFO output MB0 in FIFO mode) with code FULL and read back.
** Properties:
**   - xmit writes only inside the TX mailbox's mb_size bytes plus the
**     reserved mailbox's control word (twice TX_INACTIVE, errata
**     ERR005829), data words only up to the frame length, and the TX
**     control word last (writing the code starts the transmission);
**   - the frame comes back with the same can_id (flags included), the same
**     payload bytes, the length rounded up to the next valid DLC, BRS kept,
**     and FD frames as FD frames. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "hegel_c.h"
#include "flexcan_core_harness.h"

static void test_xmit_roundtrip (hegel_testcase *tc)
{
  struct kh K;
  struct flexcan_priv *priv;
  struct sk_buff *skb, *out;
  struct canfd_frame *cfd;
  struct flexcan_mb *rxmb;
  unsigned int sz, txoff, resoff, n;
  bool fdf, eff, rtr, brs;
  u32 id, c, ts = 0;
  u8 len;
  int err, ctrl_idx = -1, res_writes = 0;
  netdev_tx_t ret;
  char note[200];

  kh_init (tc, &K);
  priv = K.priv;
  priv->can.ctrlmode &= ~CAN_CTRLMODE_LISTENONLY;
  err = flexcan_rx_offload_setup (K.dev);
  HEGEL_ASSERT (err == 0, "flexcan_rx_offload_setup returned %d", err);
  sz = priv->mb_size;
  txoff = KH_MB_BASE + (unsigned) kh_mb_off (&K, priv->tx_mb);
  resoff = KH_MB_BASE + (unsigned) kh_mb_off (&K, priv->tx_mb_reserved);

  fdf = K.fd && hegel_draw_int (tc, 0, 1);
  eff = hegel_draw_int (tc, 0, 1);
  id = eff ? (u32) hegel_draw_int (tc, 0, 0x1fffffff) : (u32) hegel_draw_int (tc, 0, 0x7ff);
  rtr = !fdf && hegel_draw_int (tc, 0, 1);
  len = (u8) (fdf ? hegel_draw_int (tc, 0, 64) : hegel_draw_int (tc, 0, 8));
  brs = fdf && hegel_draw_int (tc, 0, 1);

  skb = calloc (1, sizeof *skb);
  if (!skb)
    abort ();
  skb->len = (unsigned int) (fdf ? CANFD_MTU : CAN_MTU);
  skb->data = calloc (1, skb->len);
  if (!skb->data)
    abort ();
  skb->kind = 3;
  cfd = (struct canfd_frame *) skb->data;
  cfd->can_id = id | (eff ? CAN_EFF_FLAG : 0) | (rtr ? CAN_RTR_FLAG : 0);
  cfd->len = len;
  if (fdf)
    cfd->flags = brs ? CANFD_BRS : 0;
  for (unsigned int b = 0; b < (fdf ? 64u : 8u); b++)
    cfd->data[b] = (u8) hegel_draw_int (tc, 0, 255);

  snprintf (note, sizeof note, "frame: %s can_id=0x%08x len=%u brs=%d; tx_mb at regs+0x%x (%u "
            "bytes), reserved at regs+0x%x", fdf ? "FD" : "CC", (unsigned) cfd->can_id, len, brs,
            txoff, sz, resoff);
  hegel_note (tc, note);

  kh_log_reset ();
  ret = flexcan_start_xmit (skb, K.dev);
  HEGEL_ASSERT (ret == NETDEV_TX_OK, "start_xmit returned %d", (int) ret);
  HEGEL_ASSERT (kshim.n_echo == 1 && kshim.echo_skb == skb, "echo skb not queued once (%d)",
                kshim.n_echo);
  HEGEL_ASSERT (!kh_rec.outside && !kh_rec.overflow, "access outside regs / log overflow");
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON reached (%d)", kshim.warns);

  for (int i = 0; i < kh_rec.n; i++) {
    const struct kh_access *a = &kh_rec.log[i];

    if (!a->write)
      continue;
    if (a->off == resoff) {
      res_writes++;
      HEGEL_ASSERT (a->val == FLEXCAN_MB_CODE_TX_INACTIVE,
                    "reserved mailbox written 0x%08x", (unsigned) a->val);
      continue;
    }
    HEGEL_ASSERT (a->off >= txoff && a->off + 4 <= txoff + sz,
                  "xmit wrote regs+0x%x outside the TX mailbox regs+0x%x..0x%x", a->off, txoff,
                  txoff + sz);
    if (a->off == txoff) {
      HEGEL_ASSERT (ctrl_idx < 0, "TX control word written twice");
      ctrl_idx = i;
    } else {
      HEGEL_ASSERT (ctrl_idx < 0, "TX mailbox regs+0x%x written after the control word",
                    a->off);
      if (a->off >= txoff + 8) {
        unsigned int w = (a->off - txoff - 8) / 4;

        HEGEL_ASSERT (w * 4 < len, "data word %u written for a %u-byte frame", w, len);
      }
    }
  }
  HEGEL_ASSERT (ctrl_idx >= 0, "TX control word never written");
  HEGEL_ASSERT (res_writes == 2, "reserved mailbox written %d times, expected 2", res_writes);

  /* loop the TX image back as a received frame */
  n = K.use_mb ? priv->offload.mb_first : 0u;
  rxmb = flexcan_get_mb (priv, (u8) n);
  HEGEL_ASSERT (rxmb != NULL && rxmb != priv->tx_mb, "no distinct RX mailbox %u", n);
  memcpy (rxmb, priv->tx_mb, sz);
  c = kh_hw_get (&rxmb->can_ctrl);
  c = (c & ~FLEXCAN_MB_CODE_MASK) | FLEXCAN_MB_CODE_RX_FULL;
  kh_hw_set (&rxmb->can_ctrl, c);
  if (!K.use_mb)
    kh_hw_set (&K.regs->iflag1, FLEXCAN_IFLAG_RX_FIFO_AVAILABLE);

  kh_log_reset ();
  out = flexcan_mailbox_read (&priv->offload, n, &ts, false);
  HEGEL_ASSERT (out != NULL && !IS_ERR (out), "read back returned %p", (void *) out);
  {
    const struct canfd_frame *r = (const struct canfd_frame *) out->data;
    u8 want_len = fdf ? kh_fd_len_round (len) : len;

    HEGEL_ASSERT (out->kind == (fdf ? 2 : 1), "frame type changed: sent %s, got kind %d",
                  fdf ? "FD" : "CC", out->kind);
    HEGEL_ASSERT (r->can_id == cfd->can_id, "can_id 0x%08x came back 0x%08x",
                  (unsigned) cfd->can_id, (unsigned) r->can_id);
    HEGEL_ASSERT (r->len == want_len, "len %u came back %u (expected %u)", len, r->len, want_len);
    for (unsigned int b = 0; b < len; b++)
      HEGEL_ASSERT (r->data[b] == cfd->data[b], "data[%u] 0x%02x came back 0x%02x", b,
                    cfd->data[b], r->data[b]);
    if (fdf)
      HEGEL_ASSERT (!!(r->flags & CANFD_BRS) == brs, "BRS %d came back %d", brs,
                    !!(r->flags & CANFD_BRS));
  }
  kshim_free_skb (out);
  kshim_free_skb (skb);
}

int main (void)
{
  hegel_run_test_n (test_xmit_roundtrip, 1000);
  return 0;
}
