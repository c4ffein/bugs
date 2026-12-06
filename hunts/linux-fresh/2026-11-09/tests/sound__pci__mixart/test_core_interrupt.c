/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* snd_mixart_interrupt (the hard handler, mixart_core.c) on a shared line,
** for any register state; and snd_mixart_threaded_irq on an empty or
** malformed outbound FIFO.
**
** Contract read from the code:
**   - OIDI clear in OMISR: IRQ_NONE, and no register is written (the line is
**     shared, another device raised it);
**   - OIDI set: interrupts masked (OMIMR = MIXART_HOST_ALL_INTERRUPT_MASKED),
**     the outbound doorbell acknowledged by writing back the value read,
**     OIDI written to OMISR, IRQ_WAKE_THREAD;
**   - the thread re-enables the doorbell interrupt (OMIMR =
**     MIXART_ALLOW_OUTBOUND_DOORBELL) when it is done, whatever the FIFO
**     held, and a tail pointer outside the outbound post stack ends the loop
**     without reading through it. */
#include "hegel_c.h"
#include "core_sim.h"

static u32 reg_rd (u32 off) { u32 v; memcpy (&v, sim.ba1 + off, 4); return v; }
static void reg_wr (u32 off, u32 v) { memcpy (sim.ba1 + off, &v, 4); }

static int writes;
static void count_writes (volatile void * addr, u32 val) { (void) addr; (void) val; writes++; }

static void test_interrupt (hegel_testcase * tc)
{
  int slot[4] = { 0, 0, 0, 0 };
  sim_setup (slot, 4);

  u32 omisr = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  u32 omimr = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  u32 odbr = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  reg_wr (MIXART_PCI_OMISR_OFFSET, omisr);
  reg_wr (MIXART_PCI_OMIMR_OFFSET, omimr);
  reg_wr (MIXART_PCI_ODBR_OFFSET, odbr);

  writes = 0;
  kshim_write_hook = count_writes;
  irqreturn_t r = snd_mixart_interrupt (0, sim.mgr);
  kshim_write_hook = NULL;

  if (!(omisr & MIXART_OIDI)) {
    HEGEL_ASSERT (r == IRQ_NONE, "OMISR %#x without OIDI: returned %d", omisr, r);
    HEGEL_ASSERT (writes == 0, "not our interrupt, yet %d register writes", writes);
  } else {
    HEGEL_ASSERT (r == IRQ_WAKE_THREAD, "OMISR %#x: returned %d", omisr, r);
    HEGEL_ASSERT (reg_rd (MIXART_PCI_OMIMR_OFFSET) == MIXART_HOST_ALL_INTERRUPT_MASKED,
                  "OMIMR %#x after the hard handler", reg_rd (MIXART_PCI_OMIMR_OFFSET));
    HEGEL_ASSERT (reg_rd (MIXART_PCI_ODBR_OFFSET) == odbr, "ODBR %#x, read %#x",
                  reg_rd (MIXART_PCI_ODBR_OFFSET), odbr);
    HEGEL_ASSERT (reg_rd (MIXART_PCI_OMISR_OFFSET) == MIXART_OIDI, "OMISR %#x",
                  reg_rd (MIXART_PCI_OMISR_OFFSET));
  }

  /* the thread on whatever the outbound post FIFO pointers say */
  u32 tail, head;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  tail = head = MSG_OUTBOUND_POST_STACK + 4 * (u32) hegel_draw_int (tc, 0, SIM_STACK_SLOTS - 1); break;
  case 1:  tail = (u32) hegel_draw_u64 (tc, 0, MIXART_BA0_SIZE + 0x1000);
           head = (u32) hegel_draw_u64 (tc, 0, MIXART_BA0_SIZE + 0x1000); break;
  default: tail = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
           head = tail + 4; break;
  }
  int in_stack = tail >= MSG_OUTBOUND_POST_STACK
              && tail < MSG_OUTBOUND_POST_STACK + MSG_BOUND_STACK_SIZE;
  hegel_assume (tc, !in_stack || tail == head);   /* a real entry is a different test */
  dev_wr (MSG_OUTBOUND_POST_TAIL, tail);
  dev_wr (MSG_OUTBOUND_POST_HEAD, head);
  char note[100];
  snprintf (note, sizeof note, "outbound post tail %#x head %#x", tail, head);
  hegel_note (tc, note);

  irqreturn_t t = snd_mixart_threaded_irq (0, sim.mgr);
  HEGEL_ASSERT (t == IRQ_HANDLED, "thread returned %d", t);
  HEGEL_ASSERT (reg_rd (MIXART_PCI_OMIMR_OFFSET) == MIXART_ALLOW_OUTBOUND_DOORBELL,
                "OMIMR %#x after the thread", reg_rd (MIXART_PCI_OMIMR_OFFSET));
  HEGEL_ASSERT (dev_rd (MSG_OUTBOUND_POST_TAIL) == tail, "tail moved %#x -> %#x on a bad FIFO",
                tail, dev_rd (MSG_OUTBOUND_POST_TAIL));
  HEGEL_ASSERT (kshim_iomem_oob == 0, "%d accesses outside the BARs", kshim_iomem_oob);
}

int main (void)
{
  hegel_run_test_n (test_interrupt, 500);
  return 0;
}
