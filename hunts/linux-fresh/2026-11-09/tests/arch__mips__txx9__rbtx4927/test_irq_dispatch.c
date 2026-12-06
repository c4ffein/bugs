/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rbtx4927_irq_dispatch (arch/mips/txx9/rbtx4927/irq.c): CP0 pending bits
** to a Linux irq.
**
** Property (model): with drawn pending bits, a drawn answer from the
** TX4927 PIC (txx9_irq) and a drawn IOC status byte, the result follows the
** priority written in the file: IP7 (cpu timer) > IP2 (PIC; the cascade
** line resolved through the IOC status) > IP0 > IP1 > none (-1).  The PIC
** is asked only when IP7 is clear and IP2 set; the IOC status is read only
** when the PIC answered the cascade line.  The result is -1 or a real irq,
** never the cascade line itself. */
#include "hegel_c.h"
#include <stdlib.h>
#include <string.h>
#include "arch/mips/txx9/rbtx4927/irq.c"
#include "rbtx_irq_stubs.h"

static void test_irq_dispatch (hegel_testcase * tc)
{
  char buf[160];
  fake_mmio_reset ();
  stub_irq_reset ();

  /* bits 8..15 matter; draw the rest too, they must be ignored */
  int pending = (int) hegel_draw_i64 (tc, 0, 0xffffffffLL);
  int kind = hegel_draw_int (tc, 0, 2);
  int pic;
  if (kind == 0)
    pic = -1;
  else if (kind == 1)
    pic = RBTX4927_IRQ_IOCINT;
  else
    pic = hegel_draw_int (tc, TXX9_IRQ_BASE, TXX9_IRQ_BASE + TX4927_NUM_IR - 1);
  int imstat = hegel_draw_int (tc, 0, 255);
  stub_txx9_irq_ret = pic;
  fake_mmio_set (RBTX4927_IMSTAT_ADDR, (uint64_t) imstat);
  snprintf (buf, sizeof buf, "pending 0x%08x, txx9_irq -> %d, IMSTAT 0x%02x",
            (unsigned) pending, pic, imstat);
  hegel_note (tc, buf);

  int got = rbtx4927_irq_dispatch (pending);

  unsigned p = (unsigned) pending;
  int expect, want_pic = 0, want_imstat = 0;
  if (p & (1u << 15))
    expect = MIPS_CPU_IRQ_BASE + 7;
  else if (p & (1u << 10)) {
    want_pic = 1;
    if (pic == RBTX4927_IRQ_IOCINT) {
      unsigned low = (unsigned) imstat & 0x1f;
      want_imstat = 1;
      expect = low ? RBTX4927_IRQ_IOC + (31 - __builtin_clz (low)) : -1;
    } else
      expect = pic;
  } else if (p & (1u << 8))
    expect = MIPS_CPU_IRQ_BASE + 0;
  else if (p & (1u << 9))
    expect = MIPS_CPU_IRQ_BASE + 1;
  else
    expect = -1;

  HEGEL_ASSERT (got == expect, "dispatch -> %d, expected %d", got, expect);
  HEGEL_ASSERT (stub_txx9_irq_calls == want_pic, "txx9_irq called %d times, expected %d",
                stub_txx9_irq_calls, want_pic);
  HEGEL_ASSERT ((int) fake_mmio_find (RBTX4927_IMSTAT_ADDR)->nreads == want_imstat,
                "IMSTAT read %u times, expected %d",
                fake_mmio_find (RBTX4927_IMSTAT_ADDR)->nreads, want_imstat);
  HEGEL_ASSERT (got != RBTX4927_IRQ_IOCINT, "dispatch returned the cascade line %d", got);
  HEGEL_ASSERT (got == -1 || (got >= MIPS_CPU_IRQ_BASE
                              && got < RBTX4927_IRQ_IOC + RBTX4927_NR_IRQ_IOC),
                "dispatch -> %d, not an irq of this board", got);
}

int main (void)
{
  hegel_run_test_n (test_irq_dispatch, 1000);
  return 0;
}
