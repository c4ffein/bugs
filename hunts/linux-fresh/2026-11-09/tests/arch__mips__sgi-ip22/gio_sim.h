/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared harness for the ip22-gio.c tests: includes the kernel file (so its
** static functions are reachable), defines the register blocks it expects,
** and simulates the GIO bus behind get_dbe().
**
** Bus model: a handful of 32-bit registers at 4-aligned bus addresses.  A
** register answers a 32-bit read with its value, an 8-bit read at byte offset
** o with byte o of the value in big-endian order (IP22 runs MIPS BE), a 16-bit
** read at offset o (0 or 2) with the matching BE halfword, unless that width
** is set to raise a bus error (DBE), or a "phantom" value overrides it (what a
** pipelined bus returns for an absent device: the comment in ip22_gio_id says
** the transfer size shows up as data).  Addresses with no register either
** fault (bus_dbe) or return the per-width phantom default. */
#ifndef GIO_SIM_H
#define GIO_SIM_H

#include <kshim.h>
#include "arch/mips/sgi-ip22/ip22-gio.c"

struct sgimc_regs  sim_mc;
struct sgioc_regs  sim_ioc;
struct hpc3_regs   sim_hpc3_0, sim_hpc3_1;
struct sgimc_regs *sgimc  = &sim_mc;
struct sgioc_regs *sgioc  = &sim_ioc;
struct hpc3_regs  *hpc3c0 = &sim_hpc3_0;
struct hpc3_regs  *hpc3c1 = &sim_hpc3_1;

#define SIM_MAX_REGS 16
struct sim_reg {
  unsigned long addr;                  /* 4-aligned */
  u32 v;
  int dbe8, dbe16, dbe32;
  int has_p8, has_p16;                 /* phantom overrides for sub-word reads */
  u8  p8;
  u16 p16;
};
static struct sim_reg sim_regs[SIM_MAX_REGS];
static int  sim_nregs;
static int  sim_bus_dbe = 1;           /* unmapped addresses fault */
static u32  sim_phantom[5] = { 0, 1, 2, 0, 4 };   /* by width, when !sim_bus_dbe */
static int  sim_pbdma_dbe = 1;         /* 2nd HPC3 absent */
static int  sim_reads;
static unsigned long sim_last_addr;

static long sim_bus_read (unsigned long addr, int size, unsigned long *val)
{
  int i;
  sim_reads++;
  sim_last_addr = addr;
  if (addr == (unsigned long) &hpc3c1->pbdma[1]) {
    if (sim_pbdma_dbe)
      return -EFAULT;
    *val = 0;
    return 0;
  }
  for (i = 0; i < sim_nregs; i++) {
    struct sim_reg *r = &sim_regs[i];
    unsigned off;
    if (r->addr != (addr & ~3UL))
      continue;
    off = (unsigned) (addr & 3);
    switch (size) {
    case 4:
      if (r->dbe32 || off) return -EFAULT;
      *val = r->v;
      return 0;
    case 2:
      if (r->dbe16 || (off & 1)) return -EFAULT;
      *val = r->has_p16 ? r->p16 : ((r->v >> (8 * (2 - off))) & 0xffff);
      return 0;
    case 1:
      if (r->dbe8) return -EFAULT;
      *val = r->has_p8 ? r->p8 : ((r->v >> (8 * (3 - off))) & 0xff);
      return 0;
    default:
      hegel_fail ("unexpected access width");
      return -EFAULT;
    }
  }
  if (sim_bus_dbe)
    return -EFAULT;
  *val = sim_phantom[size] & (size == 4 ? 0xffffffffu : size == 2 ? 0xffffu : 0xffu);
  return 0;
}

static struct sim_reg *sim_add_reg (unsigned long addr)
{
  struct sim_reg *r;
  if (sim_nregs >= SIM_MAX_REGS)
    hegel_health_fail ("too many simulated registers");
  r = &sim_regs[sim_nregs++];
  memset (r, 0, sizeof *r);
  r->addr = addr & ~3UL;
  return r;
}

static void sim_reset (void)
{
  sim_nregs = 0;
  sim_bus_dbe = 1;
  sim_pbdma_dbe = 1;
  sim_reads = 0;
  kshim_bus_read_hook = sim_bus_read;
  kshim_ndevs = 0;
  kshim_device_register_rc = 0;
  kshim_released = 0;
  kshim_root_err = 0;
  kshim_root_unregistered = 0;
  kshim_bus_register_rc = 0;
  kshim_bus = NULL;
  kshim_request_resource_calls = 0;
  kshim_loglen = 0;
  kshim_log[0] = 0;
  memset (&sim_mc, 0, sizeof sim_mc);
  memset (&sim_ioc, 0, sizeof sim_ioc);
}

/* Draw a 32-bit GIO id word: product id byte, revision byte, then the
** flag/vendor bits above, each drawn separately so each shrinks alone. */
static u32 sim_draw_id_word (hegel_testcase *tc)
{
  u32 id  = (u32) hegel_draw_int (tc, 0, 255);
  u32 rev = (u32) hegel_draw_int (tc, 0, 255);
  u32 hi  = (u32) hegel_draw_int (tc, 0, 0xffff);
  return id | (rev << 8) | (hi << 16);
}

/* What ip22_gio_id is meant to compute, from its own comment: no DBE on the
** 32-bit read is required; if the 8-bit read then faults the card is real;
** otherwise the 8-, 16- and 32-bit reads must agree on their common low
** bytes (the 16-bit read is a 16-bit value: it agrees with the low halfword
** of the 32-bit read).  A faulting 16-bit read reads as 0, as in get_dbe. */
static int spec_gio_id (unsigned long addr, u32 *res)
{
  unsigned long v32, v8, v16;
  if (sim_bus_read (addr, 4, &v32))
    return 0;
  if (sim_bus_read (addr + 3, 1, &v8)) {
    *res = (u32) v32;
    return 1;
  }
  if (sim_bus_read (addr + 2, 2, &v16))
    v16 = 0;
  if (v8 == (v16 & 0xff) && v8 == (v32 & 0xff) && v16 == (v32 & 0xffff)) {
    *res = (u32) v32;
    return 1;
  }
  return 0;
}

static const unsigned long sim_slot_base[3] = {
  GIO_SLOT_GFX_BASE, GIO_SLOT_EXP0_BASE, GIO_SLOT_EXP1_BASE
};

#endif /* GIO_SIM_H */
