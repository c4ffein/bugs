/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: the MIPS mach <irq.h> (only the irq bases asm/txx9irq.h uses). */
#ifndef SHIM_MACH_IRQ_H
#define SHIM_MACH_IRQ_H
#define I8259A_IRQ_BASE   0
#define MIPS_CPU_IRQ_BASE 16
#endif
