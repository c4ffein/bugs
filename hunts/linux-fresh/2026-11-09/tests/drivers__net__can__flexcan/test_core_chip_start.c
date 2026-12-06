/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_rx_offload_setup() + flexcan_chip_start() on every reachable
** configuration, against a device model where soft reset, freeze and
** low-power acknowledge at once (so every poll succeeds):
**   - returns 0 and leaves the state ERROR_ACTIVE;
**   - MCR: MAXMB = tx_mb_idx, FEN iff RX-FIFO mode, FDEN iff FD, SRX_DIS iff
**     not loopback, SUPV | WRN_EN | IRMQ set, unfrozen (HALT clear), enabled;
**   - on FD-capable cores FDCTRL's MBDSR0 / MBDSR1 configure a payload size
**     whose mailbox (8 + payload bytes) is exactly priv->mb_size, so the
**     driver's mailbox addressing matches the hardware's;
**   - every register write lands in a real register, in RXIMR[i] for
**     i < mb_count, or on the control word of a mailbox < mb_count (never
**     in the unused tail of a RAM block, never past the last mailbox);
**   - RX mailboxes are EMPTY (mailbox mode), the TX and the reserved TX
**     mailboxes TX_INACTIVE; CTRL's interrupt bits are still masked and
**     reg_ctrl_default has the state interrupts, ERR_MSK iff
**     BROKEN_WERR_STATE or bus-error reporting. */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_bt.h"

static bool kh_is_register (unsigned int off)
{
  if (off < KH_MB_BASE)                                   /* MCR .. DBG2, reserved3 */
    return true;
  if (off >= KH_OFF (rximr) && off < KH_OFF (rximr) + 64 * 4)
    return true;
  if (off >= KH_OFF (mecr) && off <= KH_OFF (errsr))
    return true;
  if (off >= KH_OFF (fdctrl) && off <= KH_OFF (fdcrc))
    return true;
  return false;
}

static void test_chip_start (hegel_testcase *tc)
{
  struct kh K;
  struct flexcan_priv *priv;
  struct kh_bt nb = { 0 }, db = { 0 };
  unsigned int sz, per, n;
  u32 mcr, ctrl, def;
  int err;

  kh_init (tc, &K);
  priv = K.priv;
  kh_bt_draw (tc, priv->can.bittiming_const, false, &nb, &priv->can.bittiming, "nominal");
  if (K.fd)
    kh_bt_draw (tc, priv->can.fd.data_bittiming_const, false, &db, &priv->can.fd.data_bittiming,
                "data");
  err = flexcan_rx_offload_setup (K.dev);
  HEGEL_ASSERT (err == 0, "flexcan_rx_offload_setup returned %d", err);
  sz = priv->mb_size;
  per = 512 / sz;
  n = priv->mb_count;

  kh_log_reset ();
  err = flexcan_chip_start (K.dev);
  HEGEL_ASSERT (err == 0, "flexcan_chip_start returned %d", err);
  HEGEL_ASSERT (!kh_rec.outside && !kh_rec.overflow, "access outside regs / log overflow");
  HEGEL_ASSERT (kshim.warns == 0, "WARN_ON reached (%d)", kshim.warns);
  HEGEL_ASSERT (priv->can.state == CAN_STATE_ERROR_ACTIVE, "state %d", (int) priv->can.state);

  mcr = kh_hw_get (&K.regs->mcr);
  HEGEL_ASSERT ((mcr & 0x7f) == priv->tx_mb_idx, "MCR[MAXMB]=%u, tx_mb_idx=%u",
                (unsigned) (mcr & 0x7f), priv->tx_mb_idx);
  HEGEL_ASSERT (!!(mcr & FLEXCAN_MCR_FEN) == !K.use_mb, "MCR[FEN]=%d in %s mode",
                !!(mcr & FLEXCAN_MCR_FEN), K.use_mb ? "mailbox" : "FIFO");
  HEGEL_ASSERT (!!(mcr & FLEXCAN_MCR_FDEN) == K.fd, "MCR[FDEN]=%d, fd=%d",
                !!(mcr & FLEXCAN_MCR_FDEN), K.fd);
  HEGEL_ASSERT (!!(mcr & FLEXCAN_MCR_SRX_DIS) == !(priv->can.ctrlmode & CAN_CTRLMODE_LOOPBACK),
                "MCR[SRX_DIS]=%d", !!(mcr & FLEXCAN_MCR_SRX_DIS));
  HEGEL_ASSERT ((mcr & (FLEXCAN_MCR_SUPV | FLEXCAN_MCR_WRN_EN | FLEXCAN_MCR_IRMQ)) ==
                (FLEXCAN_MCR_SUPV | FLEXCAN_MCR_WRN_EN | FLEXCAN_MCR_IRMQ),
                "MCR 0x%08x lacks SUPV/WRN_EN/IRMQ", (unsigned) mcr);
  HEGEL_ASSERT (!(mcr & (FLEXCAN_MCR_HALT | FLEXCAN_MCR_MDIS)), "MCR 0x%08x halted / disabled",
                (unsigned) mcr);

  if (K.fd_capable) {
    static const unsigned int payload[4] = { 8, 12, 32, 64 };
    u32 fdctrl = kh_hw_get (&K.regs->fdctrl);
    u32 d0 = FIELD_GET (FLEXCAN_FDCTRL_MBDSR0, fdctrl);
    u32 d1 = FIELD_GET (FLEXCAN_FDCTRL_MBDSR1, fdctrl);

    HEGEL_ASSERT (8 + payload[d0] == sz && 8 + payload[d1] == sz,
                  "FDCTRL MBDSR0=%u MBDSR1=%u (payload %u/%u) but mb_size %u", (unsigned) d0,
                  (unsigned) d1, payload[d0], payload[d1], sz);
  }

  for (int i = 0; i < kh_rec.n; i++) {
    const struct kh_access *a = &kh_rec.log[i];
    unsigned int m, in_block, idx;

    if (!a->write)
      continue;
    if (a->off >= KH_OFF (rximr) && a->off < KH_OFF (rximr) + 64 * 4) {
      HEGEL_ASSERT ((a->off - KH_OFF (rximr)) / 4 < n, "RXIMR[%u] written, mb_count %u",
                    (a->off - KH_OFF (rximr)) / 4, n);
      continue;
    }
    if (kh_is_register (a->off))
      continue;
    HEGEL_ASSERT (a->off >= KH_MB_BASE && a->off < KH_MB_BASE + 1024,
                  "write to regs+0x%x: neither a register nor message-buffer RAM", a->off);
    m = a->off - KH_MB_BASE;
    in_block = m % 512;
    HEGEL_ASSERT (in_block < per * sz, "write to the unused tail of RAM block %u (regs+0x%x)",
                  m / 512, a->off);
    idx = (m / 512) * per + in_block / sz;
    HEGEL_ASSERT (idx < n, "write to mailbox %u (regs+0x%x), mb_count %u", idx, a->off, n);
    HEGEL_ASSERT (in_block % sz == 0, "chip_start wrote inside mailbox %u at +%u", idx,
                  in_block % sz);
  }

  HEGEL_ASSERT ((kh_hw_get (&priv->tx_mb->can_ctrl) & FLEXCAN_MB_CODE_MASK) ==
                FLEXCAN_MB_CODE_TX_INACTIVE, "TX mailbox not TX_INACTIVE");
  HEGEL_ASSERT ((kh_hw_get (&priv->tx_mb_reserved->can_ctrl) & FLEXCAN_MB_CODE_MASK) ==
                FLEXCAN_MB_CODE_TX_INACTIVE, "reserved TX mailbox not TX_INACTIVE");
  if (K.use_mb)
    for (unsigned int i = priv->offload.mb_first; i <= priv->offload.mb_last; i++)
      HEGEL_ASSERT ((kh_hw_get (&flexcan_get_mb (priv, (u8) i)->can_ctrl) &
                     FLEXCAN_MB_CODE_MASK) == FLEXCAN_MB_CODE_RX_EMPTY,
                    "RX mailbox %u not EMPTY", i);

  ctrl = kh_hw_get (&K.regs->ctrl);
  def = priv->reg_ctrl_default;
  HEGEL_ASSERT (!(ctrl & FLEXCAN_CTRL_ERR_ALL), "CTRL 0x%08x has interrupts unmasked",
                (unsigned) ctrl);
  HEGEL_ASSERT ((def & FLEXCAN_CTRL_ERR_STATE) == FLEXCAN_CTRL_ERR_STATE,
                "reg_ctrl_default 0x%08x lacks the state interrupts", (unsigned) def);
  HEGEL_ASSERT (!!(def & FLEXCAN_CTRL_ERR_MSK) ==
                (!!(K.quirks & FLEXCAN_QUIRK_BROKEN_WERR_STATE) ||
                 !!(priv->can.ctrlmode & CAN_CTRLMODE_BERR_REPORTING)),
                "reg_ctrl_default ERR_MSK=%d", !!(def & FLEXCAN_CTRL_ERR_MSK));
}

int main (void)
{
  hegel_run_test_n (test_chip_start, 500);
  return 0;
}
