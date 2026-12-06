/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A behavioural model of an Intel 8254 PIT behind the shim bus, written
** from the 8254 datasheet (not from the driver), with the counting clock
** stopped: a count written to a counter is loaded into its counting
** element at once and stays there, so a later latch + read returns it.
**
**   registers: 0..2 counters, 3 control word (address = base +
**   reg * (width << regshift), width = the bus access size).
**   control word: SC (7:6) counter or 3 = read-back, RW (5:4) 0 = latch,
**   1 LSB, 2 MSB, 3 LSB then MSB, M (3:1), BCD (0).
**   read-back: bit 5 = 0 latch count, bit 4 = 0 latch status, bits 3..1
**   select counters 2..0.  status byte: OUT (7), NULL COUNT (6), the
**   counter's control bits 5..0.
**
** Every bus access is checked: right space (port vs MMIO), right width,
** aligned on a register, register 0..3.  A bad access is recorded in
** m8254.bad (the test asserts on it).  Wide reads return the byte with
** drawn garbage in the upper bits (the 8254 drives D7..D0 only).
** Include AFTER the kernel comedi_8254.c (needs the shim bus hooks). */
#ifndef I8254_MODEL_H
#define I8254_MODEL_H

#include <stdio.h>
#include <string.h>

struct m8254_ctr {
  unsigned ctrl;        /* bits 5..0 of the last control word */
  int      rw;
  int      wr_msb;      /* RW = 3: next count write is the MSB */
  int      rd_msb;      /* RW = 3: next read is the MSB */
  unsigned cr;
  unsigned ce;
  int      latched;
  unsigned ol;
  int      status_latched;
  unsigned status;
  int      out;
  int      null_count;
  unsigned nloads;      /* complete counts written */
  unsigned nmodes;      /* control words (mode set) received */
};

#define M8254_LOG 64
struct m8254 {
  uintptr_t base;
  int       width;
  unsigned  regshift;
  int       is_io;
  uint32_t  garbage;    /* upper bits on wide reads */
  struct m8254_ctr c[3];
  int       bad;
  char      bad_msg[160];
  unsigned  nwrites, nreads;
  /* write log: (reg, value) in order */
  int       log_reg[M8254_LOG];
  unsigned  log_val[M8254_LOG];
  unsigned  nlog;
};

static struct m8254 M;

static void m8254_bad (const char * what, uintptr_t a, int w, int io)
{
  if (!M.bad)
    snprintf (M.bad_msg, sizeof M.bad_msg, "%s: addr 0x%lx width %d %s (base 0x%lx width %d "
              "shift %u %s)", what, (unsigned long) a, w, io ? "port" : "mmio",
              (unsigned long) M.base, M.width, M.regshift, M.is_io ? "port" : "mmio");
  M.bad++;
}

static int m8254_decode (uintptr_t a, int w, int io)
{
  uintptr_t stride = (uintptr_t) M.width << M.regshift;
  if (io != M.is_io)       { m8254_bad ("wrong address space", a, w, io); return -1; }
  if (w != M.width)        { m8254_bad ("wrong access width", a, w, io); return -1; }
  if (a < M.base)          { m8254_bad ("below the chip", a, w, io); return -1; }
  if ((a - M.base) % stride) { m8254_bad ("between registers", a, w, io); return -1; }
  uintptr_t reg = (a - M.base) / stride;
  if (reg > 3)             { m8254_bad ("past the chip", a, w, io); return -1; }
  return (int) reg;
}

static void m8254_latch_status (struct m8254_ctr * c)
{
  if (!c->status_latched) {
    c->status = (unsigned) (c->out << 7) | (unsigned) (c->null_count << 6) | (c->ctrl & 0x3f);
    c->status_latched = 1;
  }
}

static void m8254_latch_count (struct m8254_ctr * c)
{
  if (!c->latched) {
    c->ol = c->ce & 0xffff;
    c->latched = 1;
    c->rd_msb = 0;
  }
}

static void m8254_write (uintptr_t a, int w, int io, uint32_t val)
{
  int reg = m8254_decode (a, w, io);
  if (reg < 0)
    return;
  unsigned v = val & 0xff;
  M.nwrites++;
  if (M.nlog < M8254_LOG) {
    M.log_reg[M.nlog] = reg;
    M.log_val[M.nlog] = v;
  }
  M.nlog++;
  if (reg == 3) {
    unsigned sc = v >> 6;
    if (sc == 3) {               /* read-back */
      int i;
      for (i = 0; i < 3; i++)
        if (v & (2u << i)) {
          if (!(v & 0x20)) m8254_latch_count (&M.c[i]);
          if (!(v & 0x10)) m8254_latch_status (&M.c[i]);
        }
      return;
    }
    struct m8254_ctr * c = &M.c[sc];
    int rw = (int) ((v >> 4) & 3);
    if (rw == 0) {               /* counter latch command */
      m8254_latch_count (c);
      return;
    }
    c->ctrl = v & 0x3f;
    c->rw = rw;
    c->wr_msb = 0;
    c->rd_msb = 0;
    c->latched = 0;
    c->status_latched = 0;
    c->null_count = 1;
    c->nmodes++;
    return;
  }
  struct m8254_ctr * c = &M.c[reg];
  switch (c->rw) {
  case 1: c->cr = v; break;
  case 2: c->cr = v << 8; break;
  case 3:
    if (!c->wr_msb) { c->cr = (c->cr & 0xff00) | v; c->wr_msb = 1; return; }
    c->cr = (c->cr & 0xff) | (v << 8);
    c->wr_msb = 0;
    break;
  default:
    return;                      /* no mode programmed: ignored */
  }
  c->ce = c->cr;                 /* clock stopped: loaded at once */
  c->null_count = 0;
  c->nloads++;
}

static uint32_t m8254_read (uintptr_t a, int w, int io)
{
  int reg = m8254_decode (a, w, io);
  uint32_t hi = w > 1 ? (M.garbage << 8) : 0;
  if (reg < 0)
    return 0xff | hi;
  M.nreads++;
  if (reg == 3)
    return 0xff | hi;            /* the control word is write-only */
  struct m8254_ctr * c = &M.c[reg];
  if (c->status_latched) {
    c->status_latched = 0;
    return (c->status & 0xff) | hi;
  }
  unsigned src = c->latched ? c->ol : (c->ce & 0xffff);
  unsigned byte;
  switch (c->rw) {
  case 1: byte = src & 0xff; c->latched = 0; break;
  case 2: byte = src >> 8; c->latched = 0; break;
  default:
    if (!c->rd_msb) { byte = src & 0xff; c->rd_msb = 1; }
    else { byte = (src >> 8) & 0xff; c->rd_msb = 0; c->latched = 0; }
    break;
  }
  return byte | hi;
}

/* Reset the model: chip at base, decoding (width, regshift, space);
** power-on counter contents from the test (ce0[3], out[3], may be NULL). */
static void m8254_reset (uintptr_t base, int width, unsigned regshift, int is_io,
                         uint32_t garbage, const unsigned * ce0, const int * out)
{
  int i;
  memset (&M, 0, sizeof M);
  M.base = base;
  M.width = width;
  M.regshift = regshift;
  M.is_io = is_io;
  M.garbage = garbage & 0xffffff;
  for (i = 0; i < 3; i++) {
    M.c[i].ce = ce0 ? ce0[i] & 0xffff : 0;
    M.c[i].out = out ? !!out[i] : 0;
  }
  shim_bus_read = m8254_read;
  shim_bus_write = m8254_write;
  shim_bus_accesses = 0;
}

#endif
