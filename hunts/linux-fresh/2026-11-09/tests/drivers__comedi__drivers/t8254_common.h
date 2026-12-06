/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Common harness of H10's comedi_8254 tests: the kernel's
** drivers/comedi/drivers/comedi_8254.c compiled in this translation unit
** (port I/O on), the 8254 bus model, and a generator for a chip: port or
** MMIO, register width 1/2/4, register gap shift 0..4, a base address,
** power-on counter contents and OUT pins, garbage on the upper data bits. */
#ifndef T8254_COMMON_H
#define T8254_COMMON_H

#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONFIG_HAS_IOPORT 1
#include "drivers/comedi/drivers/comedi_8254.c"
#include "i8254_model.h"

struct t8254_chip {
  struct comedi_8254 * t;
  int       is_io;
  int       width;
  unsigned  regshift;
  uintptr_t base;
};

/* Draw a chip and allocate the driver's handle on it.  osc_base is passed
** through (0 = the driver's default). */
static void t8254_draw_chip (hegel_testcase * tc, struct t8254_chip * ch, unsigned osc_base)
{
  char buf[160];
  unsigned ce0[3];
  int out[3], i;

  ch->is_io = hegel_draw_int (tc, 0, 1);
  ch->width = 1 << hegel_draw_int (tc, 0, 2);
  ch->regshift = (unsigned) hegel_draw_int (tc, 0, 4);
  if (ch->is_io)
    ch->base = 0x200u + 0x10u * (uintptr_t) hegel_draw_int (tc, 0, 0xfff);
  else
    ch->base = (uintptr_t) 0x40000000u + 0x1000u * (uintptr_t) hegel_draw_int (tc, 0, 0xffff);
  uint32_t garbage = (uint32_t) hegel_draw_int (tc, 0, 0xffffff);
  for (i = 0; i < 3; i++) {
    ce0[i] = (unsigned) hegel_draw_int (tc, 0, 0xffff);
    out[i] = hegel_draw_int (tc, 0, 1);
  }
  snprintf (buf, sizeof buf, "chip: %s base 0x%lx width %d regshift %u osc_base %u",
            ch->is_io ? "port" : "mmio", (unsigned long) ch->base, ch->width, ch->regshift,
            osc_base);
  hegel_note (tc, buf);

  m8254_reset (ch->base, ch->width, ch->regshift, ch->is_io, garbage, ce0, out);
  if (ch->is_io)
    ch->t = comedi_8254_io_alloc ((unsigned long) ch->base, osc_base, (unsigned) ch->width,
                                  ch->regshift);
  else
    ch->t = comedi_8254_mm_alloc ((void *) ch->base, osc_base, (unsigned) ch->width,
                                  ch->regshift);
  HEGEL_ASSERT (ch->t && !IS_ERR (ch->t), "alloc failed: %ld", ch->t ? PTR_ERR (ch->t) : 0L);
}

/* Draw a time base: the 8254 clock periods drivers use, or any 1..65535 ns. */
static unsigned t8254_draw_osc (hegel_testcase * tc)
{
  static const unsigned common[] = { 50, 100, 125, 200, 250, 500, 1000, 10000 };
  if (hegel_draw_int (tc, 0, 1))
    return common[hegel_draw_int (tc, 0, 7)];
  return (unsigned) hegel_draw_int (tc, 1, 65535);
}

/* Draw cmd flags: one of the rounding modes, with other flag bits sometimes. */
static unsigned t8254_draw_flags (hegel_testcase * tc)
{
  static const unsigned modes[] = { CMDF_ROUND_NEAREST, CMDF_ROUND_DOWN, CMDF_ROUND_UP,
                                    CMDF_ROUND_UP_NEXT };
  unsigned f = modes[hegel_draw_int (tc, 0, 3)];
  if (hegel_draw_int (tc, 0, 3) == 0)
    f |= (unsigned) hegel_draw_int (tc, 0, 0xffff) & ~CMDF_ROUND_MASK;
  return f;
}

static const char * t8254_round_name (unsigned flags)
{
  switch (flags & CMDF_ROUND_MASK) {
  case CMDF_ROUND_DOWN: return "down";
  case CMDF_ROUND_UP:   return "up";
  case CMDF_ROUND_UP_NEXT: return "up_next(=nearest)";
  default:              return "nearest";
  }
}

/* A bare handle for the pure divisor functions (no bus access needed). */
static struct comedi_8254 * t8254_bare (unsigned osc_base)
{
  struct comedi_8254 * t = calloc (1, sizeof *t);
  if (!t)
    abort ();
  t->osc_base = osc_base;
  return t;
}

#endif
