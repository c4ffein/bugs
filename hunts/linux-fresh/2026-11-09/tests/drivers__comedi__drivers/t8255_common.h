/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Common harness of H10's comedi_8255 tests: the kernel's
** drivers/comedi/drivers/comedi_8255.c in this translation unit (port I/O
** on), stand-ins for the three comedi core helpers it calls, the 8255 bus
** model, and a generator for a subdevice on a chip reached by port I/O,
** MMIO or a driver callback, at a drawn regbase. */
#ifndef T8255_COMMON_H
#define T8255_COMMON_H

#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONFIG_HAS_IOPORT 1
#include <linux/slab.h>
#include <linux/io.h>     /* the kernel gets in/out/read/write via comedidev.h */
#include "drivers/comedi/drivers/comedi_8255.c"
#include "comedi_core_stubs.h"
#include "i8255_model.h"

enum { T8255_IO, T8255_MM, T8255_CB };

struct t8255 {
  struct comedi_device dev;
  struct comedi_subdevice s;
  int kind;
  unsigned long regbase;
  uintptr_t chip;           /* address of register 0 */
};

static int t8255_cb_calls;
static unsigned long t8255_cb_context;

/* a driver-provided accessor: the chip at context, port I/O */
static int t8255_cb (struct comedi_device * dev, int dir, int port, int data,
                     unsigned long context)
{
  t8255_cb_calls++;
  t8255_cb_context = context;
  if (dir) {
    outb ((u8) data, context + (unsigned long) port);
    return 0;
  }
  return inb (context + (unsigned long) port);
}

static int t8255_draw (hegel_testcase * tc, struct t8255 * t, int clear_on_mode_set)
{
  char buf[160];
  unsigned pins[3];
  int i;
  memset (t, 0, sizeof *t);
  t->kind = hegel_draw_int (tc, 0, 2);
  t->regbase = 4u * (unsigned long) hegel_draw_int (tc, 0, 16);
  for (i = 0; i < 3; i++)
    pins[i] = (unsigned) hegel_draw_int (tc, 0, 255);
  t->dev.iobase = 0x300;
  t->dev.mmio = (void *) (uintptr_t) 0x60000000u;
  if (t->kind == T8255_IO)
    t->chip = t->dev.iobase + t->regbase;
  else if (t->kind == T8255_MM)
    t->chip = (uintptr_t) t->dev.mmio + t->regbase;
  else
    t->chip = 0x500 + t->regbase;
  snprintf (buf, sizeof buf, "8255 via %s, regbase 0x%lx, pins %02x %02x %02x",
            t->kind == T8255_IO ? "port" : t->kind == T8255_MM ? "mmio" : "callback",
            t->regbase, pins[0], pins[1], pins[2]);
  hegel_note (tc, buf);
  m8255_reset (t->chip, t->kind != T8255_MM, pins, clear_on_mode_set);
  t8255_cb_calls = 0;
  if (t->kind == T8255_IO)
    return subdev_8255_io_init (&t->dev, &t->s, t->regbase);
  if (t->kind == T8255_MM)
    return subdev_8255_mm_init (&t->dev, &t->s, t->regbase);
  return subdev_8255_cb_init (&t->dev, &t->s, t8255_cb, t->chip);
}

#endif
