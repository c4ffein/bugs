/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* test_core_irq_state.c with alloc_can_err_skb() failing: a controller state
** change (notably to BUS_OFF) must still be recorded in priv->can.state and
** reach can_bus_off(), with or without an error frame to report it.  If the
** driver returns early instead, the bus-off is never handled (no carrier
** off, no automatic restart) until another state interrupt happens, and a
** bus-off controller raises no further ones. */
#define KH_IRQ_NOMEM 1
#define KH_NO_MAIN 1
#include "test_core_irq_state.c"

int main (void)
{
  hegel_run_test_n (test_irq_state, 500);
  return 0;
}
