/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_IOPORT_H
#define SHIM_LINUX_IOPORT_H
#include <linux/types.h>
struct resource {
  unsigned long start;
  unsigned long end;
  const char * name;
  unsigned long flags;
};
#define IORESOURCE_IO   0x00000100
#define IORESOURCE_MEM  0x00000200
#define IORESOURCE_IRQ  0x00000400
#endif
