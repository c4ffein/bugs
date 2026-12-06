/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stubs for what arch/mips/txx9/rbtx4927/irq.c calls outside itself.
** Include AFTER the kernel irq.c (the declarations come from its headers).
** The irq core calls are recorded in per-irq tables so the tests can check
** what the board code registered. */
#ifndef RBTX_IRQ_STUBS_H
#define RBTX_IRQ_STUBS_H

#include <string.h>

/* Chip-select windows (txx9_reg_res_init fills them on real hardware).
** CE2 is where the board's IOC / LED / reset registers live. */
struct resource txx9_ce_res[8] = {
  [2] = { .start = 0x14000000UL, .end = 0x140fffffUL },
};
int (*txx9_irq_dispatch) (int pending);

#define STUB_NR_IRQS 256

struct stub_irq_rec {
  const struct irq_chip * chip;
  irq_flow_handler_t      handler;
  irq_flow_handler_t      chained;
  unsigned int            type;
  int                     nset;      /* irq_set_chip_and_handler calls */
  int                     nchained;
  int                     ntype;
};

static struct stub_irq_rec stub_irq[STUB_NR_IRQS];
static int stub_irq_out_of_range;      /* calls with irq >= STUB_NR_IRQS */
static int stub_tx4927_irq_init_calls;
static int stub_txx9_irq_calls;
static int stub_txx9_irq_ret = -1;     /* what txx9_irq() returns */

static void stub_irq_reset (void)
{
  memset (stub_irq, 0, sizeof stub_irq);
  stub_irq_out_of_range = 0;
  stub_tx4927_irq_init_calls = 0;
  stub_txx9_irq_calls = 0;
  stub_txx9_irq_ret = -1;
  txx9_irq_dispatch = NULL;
}

void handle_level_irq (struct irq_desc * desc) { (void) desc; }
void handle_simple_irq (struct irq_desc * desc) { (void) desc; }

void irq_set_chip_and_handler (unsigned int irq, const struct irq_chip * chip,
                               irq_flow_handler_t handle)
{
  if (irq >= STUB_NR_IRQS) { stub_irq_out_of_range++; return; }
  stub_irq[irq].chip = chip;
  stub_irq[irq].handler = handle;
  stub_irq[irq].nset++;
}

void irq_set_chained_handler (unsigned int irq, irq_flow_handler_t handle)
{
  if (irq >= STUB_NR_IRQS) { stub_irq_out_of_range++; return; }
  stub_irq[irq].chained = handle;
  stub_irq[irq].nchained++;
}

int irq_set_irq_type (unsigned int irq, unsigned int type)
{
  if (irq >= STUB_NR_IRQS) { stub_irq_out_of_range++; return -22; }
  stub_irq[irq].type = type;
  stub_irq[irq].ntype++;
  return 0;
}

void tx4927_irq_init (void) { stub_tx4927_irq_init_calls++; }

int txx9_irq (void)
{
  stub_txx9_irq_calls++;
  return stub_txx9_irq_ret;
}

#endif
