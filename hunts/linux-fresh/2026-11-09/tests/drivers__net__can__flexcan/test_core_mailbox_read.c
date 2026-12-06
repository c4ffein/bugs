/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_mailbox_read() against a model of the mailbox format, on every
** reachable configuration, for drawn mailbox contents (code, IDE/RTR/SRR,
** EDL/BRS/ESI on FD, DLC, timestamp, ID word, data words), a BUSY code bit
** that clears after 0-3 polls, the drop flag and a failing skb allocation:
**   - an empty mailbox (code not FULL/OVERRUN; FIFO: no AVAILABLE flag)
**     returns NULL and writes nothing;
**   - otherwise exactly one IFLAG write-back acknowledges it: BIT(n) into
**     IFLAG1 for n < 32, BIT(n - 32) into IFLAG2 above; BIT(5) into IFLAG1
**     in FIFO mode — also when dropping or out of memory;
**   - drop -> ERR_PTR(-ENOBUFS), no skb -> ERR_PTR(-ENOMEM);
**   - a decoded frame has the model's can_id (SFF from ID[28:18] / EFF from
**     ID[28:0], RTR on classic frames), len (cc / fd dlc2len), flags (FDF,
**     BRS, ESI on FD frames), data bytes (big-endian words) and timestamp;
**     OVERRUN bumps rx_over_errors and rx_errors once;
**   - every register read is IFLAG1, TIMER or inside mailbox n's own
**     mb_size bytes, and data words are read only up to the frame length.
** With KH_HOSTILE_EDL (test_core_mailbox_read_edl.c) the EDL bit may also be
** set on a non-FD interface: the read-range property then checks the
** driver does not trust it to read 64 payload bytes out of a 16-byte
** mailbox. */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_harness.h"

#ifndef KH_HOSTILE_EDL
#define KH_HOSTILE_EDL 0
#endif

static void test_mailbox_read (hegel_testcase *tc)
{
  static const u32 codes[8] = { 0x0, 0x2, 0x4, 0x6, 0x8, 0xa, 0xc, 0xe };
  struct kh K;
  struct flexcan_priv *priv;
  struct flexcan_mb *mb;
  struct sk_buff *skb;
  unsigned int n, sz, moff, nwords;
  u32 code = 0, ctrl, id, iflag1 = 0, data[16] = { 0 }, ts = 0xdeadbeef;
  bool edl, brs, esi, ide, rtr, srr, drop, present, decoded;
  u32 dlc, tstamp;
  int err, busy = 0, writes = 0;
  unsigned int exp_len = 0;
  char note[256];

  kh_init (tc, &K);
  priv = K.priv;
  err = flexcan_rx_offload_setup (K.dev);
  HEGEL_ASSERT (err == 0, "flexcan_rx_offload_setup returned %d", err);

  n = K.use_mb ? (unsigned) hegel_draw_int (tc, (int) priv->offload.mb_first,
                                            (int) priv->offload.mb_last) : 0u;
  mb = flexcan_get_mb (priv, (u8) n);
  HEGEL_ASSERT (mb != NULL, "no mailbox %u", n);
  sz = priv->mb_size;
  moff = KH_MB_BASE + (unsigned) kh_mb_off (&K, mb);
  nwords = (sz - (unsigned) sizeof (struct flexcan_mb)) / 4;

  /* the hardware's side of the mailbox */
  if (K.use_mb) {
    if (hegel_draw_int (tc, 0, 1))
      code = hegel_draw_int (tc, 0, 1) ? 0x2 : 0x6;     /* FULL / OVERRUN */
    else
      code = codes[hegel_draw_int (tc, 0, 7)];
  } else {
    code = (u32) hegel_draw_int (tc, 0, 15);
  }
  edl = (K.fd || KH_HOSTILE_EDL) && hegel_draw_int (tc, 0, 1);
  brs = edl && hegel_draw_int (tc, 0, 1);
  esi = edl && hegel_draw_int (tc, 0, 1);
  ide = hegel_draw_int (tc, 0, 1);
  rtr = !edl && hegel_draw_int (tc, 0, 1);
  srr = hegel_draw_int (tc, 0, 1);
  dlc = (u32) hegel_draw_int (tc, 0, 15);
  tstamp = (u32) hegel_draw_int (tc, 0, 0xffff);
  id = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  for (unsigned int w = 0; w < nwords; w++)
    data[w] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  ctrl = (code << 24) | (edl ? FLEXCAN_MB_CNT_EDL : 0) | (brs ? FLEXCAN_MB_CNT_BRS : 0) |
         (esi ? FLEXCAN_MB_CNT_ESI : 0) | (srr ? FLEXCAN_MB_CNT_SRR : 0) |
         (ide ? FLEXCAN_MB_CNT_IDE : 0) | (rtr ? FLEXCAN_MB_CNT_RTR : 0) |
         FLEXCAN_MB_CNT_LENGTH (dlc) | FLEXCAN_MB_CNT_TIMESTAMP (tstamp);
  kh_hw_set (&mb->can_ctrl, ctrl);
  kh_hw_set (&mb->can_id, id);
  for (unsigned int w = 0; w < nwords; w++)
    kh_hw_set (&mb->data[w], data[w]);
  if (!K.use_mb) {
    iflag1 = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu) & ~FLEXCAN_IFLAG_RX_FIFO_AVAILABLE;
    if (hegel_draw_int (tc, 0, 1))
      iflag1 |= FLEXCAN_IFLAG_RX_FIFO_AVAILABLE;
    kh_hw_set (&K.regs->iflag1, iflag1);
  }
  kh_hw_set (&K.regs->timer, (u32) hegel_draw_int (tc, 0, 0xffff));
  drop = hegel_draw_int (tc, 0, 1);
  kshim.fail_alloc = hegel_draw_int (tc, 0, 9) == 0;

  kh_log_reset ();
  if (K.use_mb) {
    busy = hegel_draw_int (tc, 0, 3);
    kh_rec.busy_off = moff;
    kh_rec.busy_left = busy;
  }
  snprintf (note, sizeof note,
            "mailbox n=%u (regs+0x%x, %u bytes) ctrl=0x%08x id=0x%08x iflag1=0x%08x busy=%d "
            "drop=%d fail_alloc=%d", n, moff, sz, (unsigned) ctrl, (unsigned) id,
            (unsigned) iflag1, busy, drop, kshim.fail_alloc);
  hegel_note (tc, note);

  skb = flexcan_mailbox_read (&priv->offload, n, &ts, drop);

  present = K.use_mb ? (code == 0x2 || code == 0x6) : !!(iflag1 & FLEXCAN_IFLAG_RX_FIFO_AVAILABLE);
  decoded = present && !drop && !kshim.fail_alloc;
  if (decoded)
    exp_len = edl ? kh_fd_dlc2len[dlc] : (dlc > 8 ? 8u : dlc);

  HEGEL_ASSERT (!kh_rec.outside, "register access outside struct flexcan_regs");
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON reached (%d)", kshim.warns);

  /* reads: IFLAG1, TIMER, or this mailbox; data only up to the length */
  for (int i = 0; i < kh_rec.n; i++) {
    const struct kh_access *a = &kh_rec.log[i];

    if (a->write) {
      writes++;
      continue;
    }
    if (a->off == KH_OFF (iflag1) || a->off == KH_OFF (timer))
      continue;
    HEGEL_ASSERT (a->off >= moff && a->off + 4 <= moff + sz,
                  "read at regs+0x%x outside mailbox %u (regs+0x%x..0x%x)", a->off, n, moff,
                  moff + sz);
    if (a->off >= moff + 8) {
      unsigned int w = (a->off - moff - 8) / 4;

      HEGEL_ASSERT (w * 4 < exp_len, "data word %u read for a frame of length %u", w, exp_len);
    }
  }

  if (!present) {
    HEGEL_ASSERT (skb == NULL, "empty mailbox (code 0x%x) returned %p", (unsigned) code,
                  (void *) skb);
    HEGEL_ASSERT (writes == 0, "empty mailbox: %d register writes", writes);
    return;
  }

  /* exactly one acknowledge */
  HEGEL_ASSERT (writes == 1, "%d register writes, expected one IFLAG write-back", writes);
  for (int i = 0; i < kh_rec.n; i++) {
    const struct kh_access *a = &kh_rec.log[i];

    if (!a->write)
      continue;
    if (!K.use_mb)
      HEGEL_ASSERT (a->off == KH_OFF (iflag1) && a->val == FLEXCAN_IFLAG_RX_FIFO_AVAILABLE,
                    "FIFO ack wrote 0x%08x to regs+0x%x", (unsigned) a->val, a->off);
    else if (n < 32)
      HEGEL_ASSERT (a->off == KH_OFF (iflag1) && a->val == (u32) BIT (n),
                    "MB%u ack wrote 0x%08x to regs+0x%x", n, (unsigned) a->val, a->off);
    else
      HEGEL_ASSERT (a->off == KH_OFF (iflag2) && a->val == (u32) BIT (n - 32),
                    "MB%u ack wrote 0x%08x to regs+0x%x", n, (unsigned) a->val, a->off);
  }

  if (K.use_mb && code == 0x6)
    HEGEL_ASSERT (K.dev->stats.rx_over_errors == 1 && K.dev->stats.rx_errors == 1,
                  "overrun: rx_over_errors=%lu rx_errors=%lu", K.dev->stats.rx_over_errors,
                  K.dev->stats.rx_errors);
  else
    HEGEL_ASSERT (K.dev->stats.rx_over_errors == 0 && K.dev->stats.rx_errors == 0,
                  "no overrun but rx_over_errors=%lu rx_errors=%lu",
                  K.dev->stats.rx_over_errors, K.dev->stats.rx_errors);

  if (drop) {
    HEGEL_ASSERT (skb == ERR_PTR (-ENOBUFS), "drop returned %p", (void *) skb);
    return;
  }
  if (kshim.fail_alloc) {
    HEGEL_ASSERT (skb == ERR_PTR (-ENOMEM), "failed allocation returned %p", (void *) skb);
    return;
  }

  HEGEL_ASSERT (skb != NULL && !IS_ERR (skb), "full mailbox returned %p", (void *) skb);
  {
    const struct canfd_frame *cfd = (const struct canfd_frame *) skb->data;
    u32 exp_id = ide ? ((id & CAN_EFF_MASK) | CAN_EFF_FLAG) : ((id >> 18) & CAN_SFF_MASK);

    if (!edl && rtr)
      exp_id |= CAN_RTR_FLAG;
    HEGEL_ASSERT (skb->kind == (edl ? 2 : 1), "skb kind %d for edl=%d", skb->kind, edl);
    HEGEL_ASSERT (cfd->can_id == exp_id, "can_id 0x%08x, expected 0x%08x", (unsigned) cfd->can_id,
                  (unsigned) exp_id);
    HEGEL_ASSERT (cfd->len == exp_len, "len %u, expected %u (dlc %u, edl %d)", cfd->len, exp_len,
                  (unsigned) dlc, edl);
    if (edl) {
      u8 exp_flags = CANFD_FDF | (brs ? CANFD_BRS : 0) | (esi ? CANFD_ESI : 0);

      HEGEL_ASSERT (cfd->flags == exp_flags, "flags 0x%02x, expected 0x%02x", cfd->flags,
                    exp_flags);
    }
    for (unsigned int b = 0; b < exp_len; b++) {
      u8 want = (u8) (data[b / 4] >> (24 - 8 * (b % 4)));

      HEGEL_ASSERT (cfd->data[b] == want, "data[%u] = 0x%02x, expected 0x%02x", b, cfd->data[b],
                    want);
    }
    HEGEL_ASSERT (ts == ctrl << 16, "timestamp 0x%08x, expected 0x%08x", (unsigned) ts,
                  (unsigned) (ctrl << 16));
  }
  kshim_free_skb (skb);
}

#ifndef KH_NO_MAIN
int main (void)
{
  hegel_run_test_n (test_mailbox_read, 1000);
  return 0;
}
#endif
