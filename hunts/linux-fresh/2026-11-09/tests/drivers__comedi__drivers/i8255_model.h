/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A behavioural model of an Intel 8255 PPI (mode 0) behind the shim bus,
** written from the datasheet: registers A, B, C (data) and control at
** base + 0..3, byte wide.  A control byte with bit 7 set is a mode set:
** bit 4 port A input, bit 1 port B input, bit 0 port C low nibble input,
** bit 3 port C high nibble input (1 = input); bits 6..5 / 2 select modes
** 1/2 (the model records them, mode 0 is what comedi uses).  The datasheet
** also says a mode set resets every output latch to 0: the model does that
** when m8255_clear_on_mode_set is on.  Bit 7 clear is a port C bit
** set/reset.  Reads return output latches on output bits and the external
** pins (drawn by the test) on input bits.  Bad accesses are recorded. */
#ifndef I8255_MODEL_H
#define I8255_MODEL_H

#include <stdio.h>
#include <string.h>

struct m8255 {
  uintptr_t base;
  int       is_io;
  unsigned  ctrl;          /* last mode-set control byte */
  unsigned  latch[3];
  unsigned  pins[3];       /* external inputs */
  int       clear_on_mode_set;
  unsigned  nctrl, ndata_writes[3], nreads;
  int       bad;
  char      bad_msg[160];
};

static struct m8255 P;

/* direction masks per port, 1 = output, from the control byte */
static unsigned m8255_out_mask (int port)
{
  switch (port) {
  case 0: return (P.ctrl & 0x10) ? 0 : 0xff;
  case 1: return (P.ctrl & 0x02) ? 0 : 0xff;
  default: return ((P.ctrl & 0x01) ? 0 : 0x0f) | ((P.ctrl & 0x08) ? 0 : 0xf0);
  }
}

static int m8255_decode (uintptr_t a, int w, int io)
{
  if (io != P.is_io || w != 1 || a < P.base || a - P.base > 3) {
    if (!P.bad)
      snprintf (P.bad_msg, sizeof P.bad_msg, "bad access 0x%lx width %d %s (chip at 0x%lx %s)",
                (unsigned long) a, w, io ? "port" : "mmio", (unsigned long) P.base,
                P.is_io ? "port" : "mmio");
    P.bad++;
    return -1;
  }
  return (int) (a - P.base);
}

static void m8255_write (uintptr_t a, int w, int io, uint32_t val)
{
  int reg = m8255_decode (a, w, io);
  unsigned v = val & 0xff;
  if (reg < 0)
    return;
  if (reg == 3) {
    if (v & 0x80) {
      P.ctrl = v;
      P.nctrl++;
      if (P.clear_on_mode_set)
        P.latch[0] = P.latch[1] = P.latch[2] = 0;
    } else {
      unsigned bit = (v >> 1) & 7;
      if (v & 1) P.latch[2] |= 1u << bit;
      else       P.latch[2] &= ~(1u << bit);
    }
    return;
  }
  P.latch[reg] = v;
  P.ndata_writes[reg]++;
}

static uint32_t m8255_read (uintptr_t a, int w, int io)
{
  int reg = m8255_decode (a, w, io);
  if (reg < 0)
    return 0xff;
  P.nreads++;
  if (reg == 3)
    return P.ctrl;
  unsigned om = m8255_out_mask (reg);
  return (P.latch[reg] & om) | (P.pins[reg] & ~om & 0xff);
}

/* The 24-bit value the chip presents on A | B << 8 | C << 16. */
static unsigned m8255_value (void)
{
  int i;
  unsigned v = 0;
  for (i = 0; i < 3; i++) {
    unsigned om = m8255_out_mask (i);
    v |= ((P.latch[i] & om) | (P.pins[i] & ~om & 0xff)) << (8 * i);
  }
  return v;
}

/* io_bits (1 = output) as the chip is configured */
static unsigned m8255_io_bits (void)
{
  return m8255_out_mask (0) | (m8255_out_mask (1) << 8) | (m8255_out_mask (2) << 16);
}

static void m8255_reset (uintptr_t base, int is_io, const unsigned * pins, int clear)
{
  int i;
  memset (&P, 0, sizeof P);
  P.base = base;
  P.is_io = is_io;
  P.clear_on_mode_set = clear;
  P.ctrl = 0x9b;          /* power-on: mode 0, all ports input */
  for (i = 0; i < 3; i++)
    P.pins[i] = pins ? pins[i] & 0xff : 0;
  shim_bus_read = m8255_read;
  shim_bus_write = m8255_write;
  shim_bus_accesses = 0;
}

#endif
