/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/irqdomain.h>: no IRQ mappings. */
#ifndef KSHIM_LINUX_IRQDOMAIN_H
#define KSHIM_LINUX_IRQDOMAIN_H
#include <kshim.h>
#define irq_create_mapping(dom, hw) ((void)(dom), (void)(hw), 0u)
#endif
