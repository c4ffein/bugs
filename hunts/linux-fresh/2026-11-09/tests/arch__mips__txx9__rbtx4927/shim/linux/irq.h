/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: the irq core calls irq.c makes; the test records them. */
#ifndef SHIM_LINUX_IRQ_H
#define SHIM_LINUX_IRQ_H
#include <linux/types.h>
struct irq_desc;
struct irq_data { unsigned int irq; };
struct irq_chip {
  const char * name;
  void (*irq_mask)   (struct irq_data * d);
  void (*irq_unmask) (struct irq_data * d);
};
typedef void (*irq_flow_handler_t) (struct irq_desc * desc);
void handle_level_irq  (struct irq_desc * desc);
void handle_simple_irq (struct irq_desc * desc);
void irq_set_chip_and_handler (unsigned int irq, const struct irq_chip * chip,
                               irq_flow_handler_t handle);
void irq_set_chained_handler  (unsigned int irq, irq_flow_handler_t handle);
int  irq_set_irq_type         (unsigned int irq, unsigned int type);
#endif
