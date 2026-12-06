/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254_io_alloc / comedi_8254_mm_alloc (drivers/comedi/drivers/
** comedi_8254.c): the kernel-doc contract.
**
** Properties, for a drawn iosize (0..8), regshift, base, osc_base and an
** allocation that may fail:
**  - iosize not in {1, 2, 4}: ERR_PTR(-EINVAL), nothing allocated, no bus
**    access;
**  - allocation failure: ERR_PTR(-ENOMEM), no bus access;
**  - otherwise a handle with the given iosize / regshift / context, osc_base
**    as given or I8254_OSC_BASE_10MHZ for 0, divisors and busy flags zero,
**    and exactly three control-word writes, one per counter, each putting
**    the counter in mode 0, binary, LSB-then-MSB ("the counters are reset by
**    setting them to I8254_MODE0"), all on the chip's control register. */
#include "t8254_common.h"

static void test_8254_alloc (hegel_testcase * tc)
{
  char buf[200];
  int i;
  int is_io = hegel_draw_int (tc, 0, 1);
  unsigned iosize = (unsigned) hegel_draw_int (tc, 0, 8);
  unsigned regshift = (unsigned) hegel_draw_int (tc, 0, 4);
  unsigned osc = hegel_draw_int (tc, 0, 1) ? 0 : (unsigned) hegel_draw_int (tc, 1, 1000000);
  int fail = hegel_draw_int (tc, 0, 1);
  uintptr_t base = is_io ? 0x300u : (uintptr_t) 0x50000000u;
  snprintf (buf, sizeof buf, "%s iosize %u regshift %u osc %u alloc %s", is_io ? "io" : "mm",
            iosize, regshift, osc, fail ? "fails" : "ok");
  hegel_note (tc, buf);

  int valid = iosize == 1 || iosize == 2 || iosize == 4;
  m8254_reset (base, valid ? (int) iosize : 1, regshift, is_io, 0, NULL, NULL);
  shim_alloc_calls = 0;
  shim_alloc_fail_at = fail ? 1 : 0;

  struct comedi_8254 * t = is_io
    ? comedi_8254_io_alloc ((unsigned long) base, osc, iosize, regshift)
    : comedi_8254_mm_alloc ((void *) base, osc, iosize, regshift);

  if (!valid) {
    HEGEL_ASSERT (IS_ERR (t) && PTR_ERR (t) == -EINVAL, "%s: got %p", buf, (void *) t);
    HEGEL_ASSERT (shim_alloc_calls == 0, "%s: allocated anyway", buf);
    HEGEL_ASSERT (shim_bus_accesses == 0, "%s: touched the bus", buf);
    return;
  }
  if (fail) {
    HEGEL_ASSERT (IS_ERR (t) && PTR_ERR (t) == -ENOMEM, "%s: got %p", buf, (void *) t);
    HEGEL_ASSERT (shim_bus_accesses == 0, "%s: touched the bus", buf);
    return;
  }
  HEGEL_ASSERT (t && !IS_ERR (t), "%s: got %p", buf, (void *) t);
  HEGEL_ASSERT (t->iosize == iosize && t->regshift == regshift && t->context == base,
                "%s: handle iosize %u regshift %u context 0x%lx", buf, t->iosize, t->regshift,
                t->context);
  HEGEL_ASSERT (t->osc_base == (osc ? osc : I8254_OSC_BASE_10MHZ), "%s: osc_base %u", buf,
                t->osc_base);
  HEGEL_ASSERT (t->divisor == 0 && t->divisor1 == 0 && t->divisor2 == 0 && t->next_div == 0
                && t->next_div1 == 0 && t->next_div2 == 0, "%s: divisors not zero", buf);
  HEGEL_ASSERT (!t->busy[0] && !t->busy[1] && !t->busy[2], "%s: busy flags set", buf);
  HEGEL_ASSERT (!M.bad, "%s: %s", buf, M.bad_msg);
  HEGEL_ASSERT (M.nwrites == 3 && M.nreads == 0, "%s: %u writes %u reads", buf, M.nwrites,
                M.nreads);
  for (i = 0; i < 3; i++) {
    HEGEL_ASSERT (M.log_reg[i] == 3, "%s: write %d went to register %d", buf, i, M.log_reg[i]);
    HEGEL_ASSERT (M.c[i].nmodes == 1 && M.c[i].ctrl == (0x30 | I8254_MODE0 | I8254_BINARY),
                  "%s: counter %d control 0x%02x (%u writes)", buf, i, M.c[i].ctrl,
                  M.c[i].nmodes);
  }
  kfree (t);
}

int main (void)
{
  hegel_run_test_n (test_8254_alloc, 500);
  return 0;
}
