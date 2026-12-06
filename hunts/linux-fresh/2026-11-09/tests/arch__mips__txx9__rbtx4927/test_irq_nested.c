/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* toshiba_rbtx4927_irq_nested (arch/mips/txx9/rbtx4927/irq.c): decoding
** the IOC status byte into a Linux irq.
**
** Property (differential): for any value of the IMSTAT register, the
** function returns -1 when none of the 5 decoded status bits is set, and
** otherwise RBTX4927_IRQ_IOC + (index of the highest set bit among them),
** computed independently with __builtin_clz.  The result always lies in
** the IOC's irq range [RBTX4927_IRQ_IOC, + RBTX4927_NR_IRQ_IOC), the range
** toshiba_rbtx4927_irq_ioc_init registered a chip for.  IMSTAT is read
** exactly once and no register is written. */
#include "hegel_c.h"
#include <stdlib.h>
#include <string.h>
#include "arch/mips/txx9/rbtx4927/irq.c"
#include "rbtx_irq_stubs.h"

static void test_irq_nested (hegel_testcase * tc)
{
  char buf[128];
  fake_mmio_reset ();
  stub_irq_reset ();

  int v = hegel_draw_int (tc, 0, 255);
  fake_mmio_set (RBTX4927_IMSTAT_ADDR, (uint64_t) v);
  snprintf (buf, sizeof buf, "IMSTAT = 0x%02x", v);
  hegel_note (tc, buf);

  int irq = toshiba_rbtx4927_irq_nested (RBTX4927_IRQ_IOCINT);

  unsigned low = (unsigned) v & 0x1f;
  int expect = low ? RBTX4927_IRQ_IOC + (31 - __builtin_clz (low)) : -1;
  HEGEL_ASSERT (irq == expect, "IMSTAT 0x%02x: got irq %d, expected %d", v, irq, expect);
  if (irq != -1)
    HEGEL_ASSERT (irq >= RBTX4927_IRQ_IOC && irq < RBTX4927_IRQ_IOC + RBTX4927_NR_IRQ_IOC,
                  "IMSTAT 0x%02x: irq %d outside the IOC range [%d, %d)", v, irq,
                  RBTX4927_IRQ_IOC, RBTX4927_IRQ_IOC + RBTX4927_NR_IRQ_IOC);

  struct fake_mmio_reg * st = fake_mmio_find (RBTX4927_IMSTAT_ADDR);
  HEGEL_ASSERT (st->nreads == 1, "IMSTAT read %u times", st->nreads);
  HEGEL_ASSERT (fake_mmio_seq == 0, "decoding wrote %lu registers", fake_mmio_seq);
}

int main (void)
{
  hegel_run_test_n (test_irq_nested, 500);
  return 0;
}
