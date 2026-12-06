/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: port and memory-mapped I/O routed to a bus model the test installs
** (shim_bus_read / shim_bus_write).  is_io = 1 for in/out, 0 for MMIO.
** Every access is counted in shim_bus_accesses. */
#ifndef SHIM_LINUX_IO_H
#define SHIM_LINUX_IO_H
#include <stdint.h>
#include <linux/types.h>
typedef uint32_t (*shim_bus_read_fn)  (uintptr_t addr, int width, int is_io);
typedef void     (*shim_bus_write_fn) (uintptr_t addr, int width, int is_io, uint32_t val);
static shim_bus_read_fn  shim_bus_read;
static shim_bus_write_fn shim_bus_write;
static unsigned long     shim_bus_accesses;
static inline uint32_t shim_bus_r (uintptr_t a, int w, int io)
{
  shim_bus_accesses++;
  return shim_bus_read ? shim_bus_read (a, w, io) : 0;
}
static inline void shim_bus_w (uintptr_t a, int w, int io, uint32_t v)
{
  shim_bus_accesses++;
  if (shim_bus_write)
    shim_bus_write (a, w, io, v);
}
static inline u8  readb (const volatile void * a) { return (u8)  shim_bus_r ((uintptr_t) a, 1, 0); }
static inline u16 readw (const volatile void * a) { return (u16) shim_bus_r ((uintptr_t) a, 2, 0); }
static inline u32 readl (const volatile void * a) { return (u32) shim_bus_r ((uintptr_t) a, 4, 0); }
static inline void writeb (u8 v, volatile void * a)  { shim_bus_w ((uintptr_t) a, 1, 0, v); }
static inline void writew (u16 v, volatile void * a) { shim_bus_w ((uintptr_t) a, 2, 0, v); }
static inline void writel (u32 v, volatile void * a) { shim_bus_w ((uintptr_t) a, 4, 0, v); }
static inline u8  inb (unsigned long p) { return (u8)  shim_bus_r ((uintptr_t) p, 1, 1); }
static inline u16 inw (unsigned long p) { return (u16) shim_bus_r ((uintptr_t) p, 2, 1); }
static inline u32 inl (unsigned long p) { return (u32) shim_bus_r ((uintptr_t) p, 4, 1); }
static inline void outb (u8 v, unsigned long p)  { shim_bus_w ((uintptr_t) p, 1, 1, v); }
static inline void outw (u16 v, unsigned long p) { shim_bus_w ((uintptr_t) p, 2, 1, v); }
static inline void outl (u32 v, unsigned long p) { shim_bus_w ((uintptr_t) p, 4, 1, v); }
#endif
