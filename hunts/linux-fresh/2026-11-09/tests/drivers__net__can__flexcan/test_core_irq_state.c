/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* flexcan_irq_state() against a model of the error-state decoding, for a
** drawn previous state (active / warning / passive / bus-off), ESR word,
** ECR error counters (upper bits drawn too) and timer:
**   FLT_CONF = ESR[5:4]: 0 -> per direction WARNING if TX_WRN / RX_WRN
**   else ACTIVE, new = max; 1 -> PASSIVE, 2/3 -> BUS_OFF, attributed to the
**   direction(s) with the larger error counter (both on a tie).
** Properties: no change -> nothing allocated, queued or called; a change ->
** can_change_state() once with the model's (tx, rx) whose max is the new
** state (so the CAN core never sees a "state did not change" call), the
** state recorded, can_bus_off() exactly when the new state is BUS_OFF, one
** error frame queued with timestamp TIMER << 16.
** KH_IRQ_NOMEM (test_core_irq_state_nomem.c): alloc_can_err_skb() fails;
** the state change and the bus-off handling must still happen
** (can_change_state() accepts a NULL frame for exactly this case). */
#include <stdint.h>
#include <stdio.h>
#include "hegel_c.h"
#include "flexcan_core_harness.h"

#ifndef KH_IRQ_NOMEM
#define KH_IRQ_NOMEM 0
#endif

static void test_irq_state (hegel_testcase *tc)
{
  struct kh K;
  struct flexcan_priv *priv;
  enum can_state old, mtx, mrx, mnew;
  u32 esr, ecr, timer, flt, txerr, rxerr;
  char note[160];

  kh_init (tc, &K);
  priv = K.priv;
  old = (enum can_state) hegel_draw_int (tc, CAN_STATE_ERROR_ACTIVE, CAN_STATE_BUS_OFF);
  priv->can.state = old;
  esr = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  txerr = (u32) hegel_draw_int (tc, 0, 255);
  rxerr = (u32) hegel_draw_int (tc, 0, 255);
  ecr = txerr | (rxerr << 8) | ((u32) hegel_draw_int (tc, 0, 0xffff) << 16);
  timer = (u32) hegel_draw_int (tc, 0, 0xffff);
  kh_hw_set (&K.regs->ecr, ecr);
  kh_hw_set (&K.regs->timer, timer);
  kshim.fail_alloc = KH_IRQ_NOMEM;
  snprintf (note, sizeof note, "old_state=%d esr=0x%08x txerr=%u rxerr=%u ecr=0x%08x", (int) old,
            (unsigned) esr, (unsigned) txerr, (unsigned) rxerr, (unsigned) ecr);
  hegel_note (tc, note);

  /* model */
  flt = (esr >> 4) & 0x3;
  if (flt == 0) {
    mtx = (esr & FLEXCAN_ESR_TX_WRN) ? CAN_STATE_ERROR_WARNING : CAN_STATE_ERROR_ACTIVE;
    mrx = (esr & FLEXCAN_ESR_RX_WRN) ? CAN_STATE_ERROR_WARNING : CAN_STATE_ERROR_ACTIVE;
    mnew = mtx > mrx ? mtx : mrx;
  } else {
    mnew = flt == 1 ? CAN_STATE_ERROR_PASSIVE : CAN_STATE_BUS_OFF;
    mrx = rxerr >= txerr ? mnew : CAN_STATE_ERROR_ACTIVE;
    mtx = rxerr <= txerr ? mnew : CAN_STATE_ERROR_ACTIVE;
  }

  flexcan_irq_state (K.dev, esr);
  HEGEL_ASSERT (kshim.warns == 0, "WARN reached (%d)", kshim.warns);

  if (mnew == old) {
    HEGEL_ASSERT (kshim.n_alloc == 0 && kshim.n_change_state == 0 && kshim.n_bus_off == 0 &&
                  kshim.n_queue == 0,
                  "state unchanged (%d) but alloc=%d change_state=%d bus_off=%d queue=%d",
                  (int) old, kshim.n_alloc, kshim.n_change_state, kshim.n_bus_off,
                  kshim.n_queue);
    HEGEL_ASSERT (priv->can.state == old, "state %d -> %d without a change", (int) old,
                  (int) priv->can.state);
    return;
  }

  if (KH_IRQ_NOMEM) {
    HEGEL_ASSERT (priv->can.state == mnew,
                  "no memory for the error frame: state stays %d, controller is in %d",
                  (int) priv->can.state, (int) mnew);
    HEGEL_ASSERT (kshim.n_bus_off == (mnew == CAN_STATE_BUS_OFF),
                  "no memory for the error frame: can_bus_off called %d times, new state %d",
                  kshim.n_bus_off, (int) mnew);
    return;
  }

  HEGEL_ASSERT (kshim.n_change_state == 1, "can_change_state called %d times",
                kshim.n_change_state);
  HEGEL_ASSERT (kshim.cs_tx == mtx && kshim.cs_rx == mrx, "can_change_state(tx=%d, rx=%d), "
                "model (tx=%d, rx=%d)", (int) kshim.cs_tx, (int) kshim.cs_rx, (int) mtx, (int) mrx);
  HEGEL_ASSERT ((kshim.cs_tx > kshim.cs_rx ? kshim.cs_tx : kshim.cs_rx) == mnew,
                "max(tx=%d, rx=%d) != new state %d", (int) kshim.cs_tx, (int) kshim.cs_rx,
                (int) mnew);
  HEGEL_ASSERT (priv->can.state == mnew, "state %d, expected %d", (int) priv->can.state,
                (int) mnew);
  HEGEL_ASSERT (kshim.n_bus_off == (mnew == CAN_STATE_BUS_OFF), "can_bus_off x%d for state %d",
                kshim.n_bus_off, (int) mnew);
  HEGEL_ASSERT (kshim.n_queue == 1 && kshim.queued != NULL, "error frame queued %d times",
                kshim.n_queue);
  HEGEL_ASSERT (kshim.queue_ts == timer << 16, "timestamp 0x%08x, expected 0x%08x",
                (unsigned) kshim.queue_ts, (unsigned) (timer << 16));
  {
    const struct can_frame *cf = (const struct can_frame *) kshim.queued->data;

    HEGEL_ASSERT (cf->can_id & CAN_ERR_FLAG, "queued frame is not an error frame (0x%08x)",
                  (unsigned) cf->can_id);
  }
  kshim_free_skb (kshim.queued);
}

#ifndef KH_NO_MAIN
int main (void)
{
  hegel_run_test_n (test_irq_state, 1000);
  return 0;
}
#endif
