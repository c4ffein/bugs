/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rbtx4927_irq_setup + the IOC irq_chip (arch/mips/txx9/rbtx4927/irq.c).
**
** Starting from arbitrary IMASK / SOFTINT register contents:
**  1. setup (contract): installs rbtx4927_irq_dispatch, calls
**     tx4927_irq_init once, masks every IOC interrupt (IMASK = 0), clears
**     SoftInt (SOFTINT = 0), registers a chip with mask + unmask and
**     handle_level_irq for exactly the RBTX4927_NR_IRQ_IOC irqs of the IOC
**     range (no irq outside it), chains the cascade line
**     RBTX4927_IRQ_IOCINT, and makes the onboard ethernet irq level-high.
**  2. mask / unmask (model): a drawn sequence of irq_mask / irq_unmask
**     calls through the REGISTERED chip on drawn IOC irqs keeps IMASK
**     equal to a one-byte model: unmask sets bit (irq - IOC), mask clears
**     it, other bits never change. */
#include "hegel_c.h"
#include <stdlib.h>
#include <string.h>
#include "arch/mips/txx9/rbtx4927/irq.c"
#include "rbtx_irq_stubs.h"

static void test_irq_setup_mask (hegel_testcase * tc)
{
  char buf[160];
  int i;
  fake_mmio_reset ();
  stub_irq_reset ();

  int imask0 = hegel_draw_int (tc, 0, 255);
  int softint0 = hegel_draw_int (tc, 0, 255);
  fake_mmio_set (RBTX4927_IMASK_ADDR, (uint64_t) imask0);
  fake_mmio_set (RBTX4927_SOFTINT_ADDR, (uint64_t) softint0);

  rbtx4927_irq_setup ();

  HEGEL_ASSERT (txx9_irq_dispatch == rbtx4927_irq_dispatch, "dispatch hook not installed");
  HEGEL_ASSERT (stub_tx4927_irq_init_calls == 1, "tx4927_irq_init called %d times",
                stub_tx4927_irq_init_calls);
  HEGEL_ASSERT (fake_mmio_get (RBTX4927_IMASK_ADDR) == 0, "IMASK = 0x%02llx after setup",
                (unsigned long long) fake_mmio_get (RBTX4927_IMASK_ADDR));
  HEGEL_ASSERT (fake_mmio_get (RBTX4927_SOFTINT_ADDR) == 0, "SOFTINT = 0x%02llx after setup",
                (unsigned long long) fake_mmio_get (RBTX4927_SOFTINT_ADDR));
  HEGEL_ASSERT (stub_irq_out_of_range == 0, "%d irq calls beyond irq %d",
                stub_irq_out_of_range, STUB_NR_IRQS);

  int nchips = 0;
  for (i = 0; i < STUB_NR_IRQS; i++) {
    int in_ioc = i >= RBTX4927_IRQ_IOC && i < RBTX4927_IRQ_IOC + RBTX4927_NR_IRQ_IOC;
    if (stub_irq[i].nset)
      nchips++;
    if (in_ioc) {
      HEGEL_ASSERT (stub_irq[i].nset == 1, "IOC irq %d: chip set %d times", i, stub_irq[i].nset);
      HEGEL_ASSERT (stub_irq[i].chip && stub_irq[i].chip->irq_mask && stub_irq[i].chip->irq_unmask,
                    "IOC irq %d: chip without mask/unmask", i);
      HEGEL_ASSERT (stub_irq[i].handler == handle_level_irq, "IOC irq %d: not level", i);
    } else {
      HEGEL_ASSERT (stub_irq[i].nset == 0, "irq %d outside the IOC got a chip", i);
    }
  }
  HEGEL_ASSERT (nchips == RBTX4927_NR_IRQ_IOC, "%d chips registered, expected %d", nchips,
                RBTX4927_NR_IRQ_IOC);
  HEGEL_ASSERT (stub_irq[RBTX4927_IRQ_IOCINT].chained == handle_simple_irq,
                "cascade irq %d not chained", RBTX4927_IRQ_IOCINT);
  HEGEL_ASSERT (stub_irq[RBTX4927_RTL_8019_IRQ].ntype == 1
                && stub_irq[RBTX4927_RTL_8019_IRQ].type == IRQF_TRIGGER_HIGH,
                "ethernet irq %d type 0x%x (set %d times)", RBTX4927_RTL_8019_IRQ,
                stub_irq[RBTX4927_RTL_8019_IRQ].type, stub_irq[RBTX4927_RTL_8019_IRQ].ntype);

  /* mask / unmask sequence against a byte model */
  uint8_t model = 0;
  hegel_collection c = hegel_collection_new (tc, 0, 40);
  while (hegel_collection_more (tc, c)) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int bit = hegel_draw_int (tc, 0, RBTX4927_NR_IRQ_IOC - 1);
    int unmask = hegel_draw_int (tc, 0, 1);
    hegel_stop_span (tc, 0);

    struct irq_data d = { .irq = (unsigned) (RBTX4927_IRQ_IOC + bit) };
    const struct irq_chip * chip = stub_irq[d.irq].chip;
    snprintf (buf, sizeof buf, "%s irq %u (bit %d)", unmask ? "unmask" : "mask", d.irq, bit);
    hegel_note (tc, buf);
    if (unmask) {
      chip->irq_unmask (&d);
      model |= (uint8_t) (1u << bit);
    } else {
      chip->irq_mask (&d);
      model &= (uint8_t) ~(1u << bit);
    }
    uint64_t reg = fake_mmio_get (RBTX4927_IMASK_ADDR);
    HEGEL_ASSERT (reg == model, "IMASK = 0x%02llx, model 0x%02x", (unsigned long long) reg, model);
  }
  hegel_collection_free (tc, c);
}

int main (void)
{
  hegel_run_test_n (test_irq_setup_mask, 500);
  return 0;
}
