/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: MMIO accessors over a fake register file keyed by address.
** The board code computes register addresses from constants and casts them
** to pointers; these accessors never dereference them, they look the
** address up in fake_mmio[].  Every write gets a global sequence number so
** tests can check the order of register writes.  A register can be given a
** read delay: the next k reads return 0 before the stored value shows. */
#ifndef SHIM_ASM_IO_H
#define SHIM_ASM_IO_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <linux/types.h>

/* 32-bit MIPS KSEG1 (uncached) — mach-generic/spaces.h IO_BASE */
#define IO_BASE 0xa0000000UL
#define KSEG1   0xa0000000UL

#define FAKE_MMIO_SLOTS 128

struct fake_mmio_reg {
  uintptr_t addr;
  uint64_t  val;
  unsigned  nreads;
  unsigned  nwrites;
  unsigned long first_write_seq;
  unsigned long last_write_seq;
  unsigned  read_delay;   /* reads left that return 0 */
  int       used;
};

static struct fake_mmio_reg fake_mmio[FAKE_MMIO_SLOTS];
static unsigned long fake_mmio_seq;

static inline void fake_mmio_reset (void)
{
  memset (fake_mmio, 0, sizeof fake_mmio);
  fake_mmio_seq = 0;
}

static inline struct fake_mmio_reg * fake_mmio_find (uintptr_t a)
{
  int i;
  for (i = 0; i < FAKE_MMIO_SLOTS; i++)
    if (fake_mmio[i].used && fake_mmio[i].addr == a)
      return &fake_mmio[i];
  for (i = 0; i < FAKE_MMIO_SLOTS; i++)
    if (!fake_mmio[i].used) {
      fake_mmio[i].used = 1;
      fake_mmio[i].addr = a;
      return &fake_mmio[i];
    }
  abort ();   /* more distinct registers than slots: grow FAKE_MMIO_SLOTS */
}

/* Test-side access (no read/write accounting). */
static inline uint64_t fake_mmio_get (uintptr_t a) { return fake_mmio_find (a)->val; }
static inline void fake_mmio_set (uintptr_t a, uint64_t v) { fake_mmio_find (a)->val = v; }
static inline void fake_mmio_set_read_delay (uintptr_t a, unsigned k)
{
  fake_mmio_find (a)->read_delay = k;
}

static inline uint64_t fake_mmio_read (const volatile void * p)
{
  struct fake_mmio_reg * r = fake_mmio_find ((uintptr_t) p);
  r->nreads++;
  if (r->read_delay) {
    r->read_delay--;
    return 0;
  }
  return r->val;
}

static inline void fake_mmio_write (uint64_t v, volatile void * p)
{
  struct fake_mmio_reg * r = fake_mmio_find ((uintptr_t) p);
  r->val = v;
  r->nwrites++;
  r->last_write_seq = ++fake_mmio_seq;
  if (!r->first_write_seq)
    r->first_write_seq = r->last_write_seq;
}

static inline u8  readb (const volatile void * p) { return (u8) fake_mmio_read (p); }
static inline u16 readw (const volatile void * p) { return (u16) fake_mmio_read (p); }
static inline u32 readl (const volatile void * p) { return (u32) fake_mmio_read (p); }
static inline void writeb (u8 v, volatile void * p)  { fake_mmio_write (v, p); }
static inline void writew (u16 v, volatile void * p) { fake_mmio_write (v, p); }
static inline void writel (u32 v, volatile void * p) { fake_mmio_write (v, p); }
static inline u64 __raw_readq (const volatile void * p) { return fake_mmio_read (p); }
static inline void __raw_writeq (u64 v, volatile void * p) { fake_mmio_write (v, p); }
#define ____raw_readq  __raw_readq
#define ____raw_writeq __raw_writeq

#define mmiowb() do { } while (0)
#define iob()    do { } while (0)

static unsigned long mips_io_port_base;
static inline void set_io_port_base (unsigned long base) { mips_io_port_base = base; }

#endif
