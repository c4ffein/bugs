/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Register model for the PFD tests: one 32-bit register at TPFD_BASE with
** the i.MX SET / CLR / TOG aliases at +0x4 / +0x8 / +0xc (write 1 to set /
** clear / toggle bits).  For PFDv2 (one plain register) the test sets
** vld_bit: that bit reads 1 when the PFD "can settle" (drawn), else 0;
** writes to it are ignored.  Other addresses are recorded as bad. */
#ifndef TPFD_MODEL_H
#define TPFD_MODEL_H

#include <string.h>

#define TPFD_BASE ((uintptr_t) 0x20c8100u)

struct tpfd_model {
  uint32_t v;
  int      vld_bit;       /* -1: no valid bit */
  int      can_settle;
  unsigned nwrites, nset, nclr, ntog, nplain;
  int      bad;
};
static struct tpfd_model FM;

static uint32_t tpfd_read (uintptr_t a)
{
  if (a != TPFD_BASE) { FM.bad++; return 0; }
  uint32_t v = FM.v;
  if (FM.vld_bit >= 0) {
    v &= ~(1u << FM.vld_bit);
    if (FM.can_settle)
      v |= 1u << FM.vld_bit;
  }
  return v;
}

static void tpfd_write (uintptr_t a, uint32_t v)
{
  uint32_t keep = FM.vld_bit >= 0 ? (1u << FM.vld_bit) : 0;
  FM.nwrites++;
  if (a == TPFD_BASE)            { FM.v = (v & ~keep) | (FM.v & keep); FM.nplain++; }
  else if (a == TPFD_BASE + 0x4) { FM.v |= v & ~keep; FM.nset++; }
  else if (a == TPFD_BASE + 0x8) { FM.v &= ~(v & ~keep); FM.nclr++; }
  else if (a == TPFD_BASE + 0xc) { FM.v ^= v & ~keep; FM.ntog++; }
  else FM.bad++;
}

static void tpfd_reset_model (uint32_t v0, int vld_bit, int can_settle)
{
  memset (&FM, 0, sizeof FM);
  FM.v = v0;
  FM.vld_bit = vld_bit;
  FM.can_settle = can_settle;
  shim_mmio_read = tpfd_read;
  shim_mmio_write = tpfd_write;
}

/* The PFD output for a fraction: parent * 18 / frac, floored (both
** drivers compute it so). */
static uint64_t tpfd_out (uint64_t parent, unsigned frac)
{
  return parent * 18 / frac;
}

/* The frac the driver means to pick for a target: round(parent * 18 /
** target) clamped to 12..35, computed without truncation. */
static unsigned tpfd_frac_for (uint64_t parent, uint64_t target)
{
  uint64_t f = (parent * 18 + target / 2) / target;
  if (f < 12) f = 12;
  if (f > 35) f = 35;
  return (unsigned) f;
}

static unsigned long tpfd_draw_parent (hegel_testcase * tc)
{
  int k = hegel_draw_int (tc, 0, 3);
  if (k == 0) return 480000000UL;
  if (k == 1) return 528000000UL;
  return (unsigned long) hegel_draw_u64 (tc, 1000000, 2000000000);
}

#endif
