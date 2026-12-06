/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: 32-bit MMIO routed to a register model the test installs. */
#ifndef SHIM_LINUX_IO_H
#define SHIM_LINUX_IO_H
#include <stdint.h>
#include <linux/types.h>
#include <linux/delay.h>
typedef uint32_t (*shim_mmio_read_fn)  (uintptr_t addr);
typedef void     (*shim_mmio_write_fn) (uintptr_t addr, uint32_t val);
static shim_mmio_read_fn  shim_mmio_read;
static shim_mmio_write_fn shim_mmio_write;
static unsigned long shim_mmio_reads, shim_mmio_writes;
static inline u32 readl (const volatile void * a)
{
  shim_mmio_reads++;
  return shim_mmio_read ? shim_mmio_read ((uintptr_t) a) : 0;
}
static inline void writel (u32 v, volatile void * a)
{
  shim_mmio_writes++;
  if (shim_mmio_write)
    shim_mmio_write ((uintptr_t) a, v);
}
#define readl_relaxed(a)     readl (a)
#define writel_relaxed(v, a) writel ((v), (a))
#endif
