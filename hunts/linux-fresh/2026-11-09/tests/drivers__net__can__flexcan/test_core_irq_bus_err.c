/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_irq_bus_err() against a model, for any ESR word: one error frame
** queued (timestamp TIMER << 16) with CAN_ERR_FLAG | PROT | BUSERROR (| ACK
** on an ACK error), data[2] the OR of BIT1 / BIT0 / BIT (CRC) / FORM / STUFF
** for the ESR bits set, data[3] the location (CRC sequence wins over the ACK
** slot when both are flagged, as the code orders them), len CAN_ERR_DLC,
** the other payload bytes zero; bus_error +1, tx_errors +1 iff a
** BIT1/BIT0/ACK error, rx_errors +1 iff a CRC/FRM/STF error. */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_harness.h"

static void test_irq_bus_err (hegel_testcase *tc)
{
  struct kh K;
  u32 esr, timer, exp_id;
  u8 d2 = 0, d3 = 0;
  bool txe, rxe;
  char note[96];

  kh_init (tc, &K);
  esr = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  timer = (u32) hegel_draw_int (tc, 0, 0xffff);
  kh_hw_set (&K.regs->timer, timer);
  snprintf (note, sizeof note, "esr=0x%08x timer=0x%04x", (unsigned) esr, (unsigned) timer);
  hegel_note (tc, note);

  flexcan_irq_bus_err (K.dev, esr);

  exp_id = CAN_ERR_FLAG | CAN_ERR_PROT | CAN_ERR_BUSERROR;
  if (esr & FLEXCAN_ESR_BIT1_ERR)
    d2 |= CAN_ERR_PROT_BIT1;
  if (esr & FLEXCAN_ESR_BIT0_ERR)
    d2 |= CAN_ERR_PROT_BIT0;
  if (esr & FLEXCAN_ESR_ACK_ERR) {
    exp_id |= CAN_ERR_ACK;
    d3 = CAN_ERR_PROT_LOC_ACK;
  }
  if (esr & FLEXCAN_ESR_CRC_ERR) {
    d2 |= CAN_ERR_PROT_BIT;
    d3 = CAN_ERR_PROT_LOC_CRC_SEQ;
  }
  if (esr & FLEXCAN_ESR_FRM_ERR)
    d2 |= CAN_ERR_PROT_FORM;
  if (esr & FLEXCAN_ESR_STF_ERR)
    d2 |= CAN_ERR_PROT_STUFF;
  txe = esr & (FLEXCAN_ESR_BIT1_ERR | FLEXCAN_ESR_BIT0_ERR | FLEXCAN_ESR_ACK_ERR);
  rxe = esr & (FLEXCAN_ESR_CRC_ERR | FLEXCAN_ESR_FRM_ERR | FLEXCAN_ESR_STF_ERR);

  HEGEL_ASSERT (kshim.warns == 0, "WARN reached (%d)", kshim.warns);
  HEGEL_ASSERT (kshim.n_queue == 1 && kshim.queued != NULL, "error frame queued %d times",
                kshim.n_queue);
  HEGEL_ASSERT (kshim.queue_ts == timer << 16, "timestamp 0x%08x, expected 0x%08x",
                (unsigned) kshim.queue_ts, (unsigned) (timer << 16));
  {
    const struct can_frame *cf = (const struct can_frame *) kshim.queued->data;

    HEGEL_ASSERT (cf->can_id == exp_id, "can_id 0x%08x, expected 0x%08x", (unsigned) cf->can_id,
                  (unsigned) exp_id);
    HEGEL_ASSERT (cf->len == CAN_ERR_DLC, "len %u", cf->len);
    HEGEL_ASSERT (cf->data[2] == d2, "data[2] 0x%02x, expected 0x%02x", cf->data[2], d2);
    HEGEL_ASSERT (cf->data[3] == d3, "data[3] 0x%02x, expected 0x%02x", cf->data[3], d3);
    for (int i = 0; i < CAN_MAX_DLEN; i++)
      if (i != 2 && i != 3)
        HEGEL_ASSERT (cf->data[i] == 0, "data[%d] = 0x%02x", i, cf->data[i]);
  }
  HEGEL_ASSERT (K.priv->can.can_stats.bus_error == 1, "bus_error %u",
                (unsigned) K.priv->can.can_stats.bus_error);
  HEGEL_ASSERT (K.dev->stats.tx_errors == (txe ? 1u : 0u), "tx_errors %lu, tx error %d",
                K.dev->stats.tx_errors, txe);
  HEGEL_ASSERT (K.dev->stats.rx_errors == (rxe ? 1u : 0u), "rx_errors %lu, rx error %d",
                K.dev->stats.rx_errors, rxe);
  kshim_free_skb (kshim.queued);
}

int main (void)
{
  hegel_run_test_n (test_irq_bus_err, 500);
  return 0;
}
