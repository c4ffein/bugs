/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* comedi_8254 register access (drivers/comedi/drivers/comedi_8254.c) against
** an 8254 datasheet model (i8254_model.h), for every bus flavour the driver
** supports: port or MMIO, 8/16/32-bit registers, register gap shift 0..4.
**
** Properties (model), over a drawn sequence of API calls with drawn counter
** numbers (0..3; 3 is invalid), values (up to 0x1ffff) and modes (0..15):
**  - every bus access lands on one of the chip's 4 registers, with the
**    configured width and address space (no access between or past them);
**  - alloc leaves each counter in mode 0, binary, LSB-then-MSB;
**  - set_mode / load program exactly the control word asked for, and reject
**    (no bus access, -EINVAL) a counter > 2 or a mode > MODE5|BCD;
**  - write / load of a value <= 0xffff makes the counter's count that value
**    (low byte first); a value > 0xffff or counter > 2 touches nothing;
**  - read returns the counter's count (latched, LSB then MSB, upper data
**    bits of wide registers ignored), and read of counter 3 returns 0;
**  - status returns the chip's status byte (OUT, NULL, control bits). */
#include "t8254_common.h"

enum { OP_SET_MODE, OP_WRITE, OP_READ, OP_STATUS, OP_LOAD, OP_N };

static void test_8254_regio (hegel_testcase * tc)
{
  char buf[200];
  struct t8254_chip ch;
  int i;

  t8254_draw_chip (tc, &ch, 0);
  HEGEL_ASSERT (!M.bad, "alloc: %s", M.bad_msg);
  HEGEL_ASSERT (ch.t->osc_base == I8254_OSC_BASE_10MHZ, "default osc_base %u", ch.t->osc_base);
  for (i = 0; i < 3; i++) {
    HEGEL_ASSERT (M.c[i].nmodes == 1, "alloc: counter %d got %u mode writes", i, M.c[i].nmodes);
    HEGEL_ASSERT (M.c[i].ctrl == (0x30 | I8254_MODE0 | I8254_BINARY),
                  "alloc: counter %d control 0x%02x", i, M.c[i].ctrl);
  }

  hegel_collection c = hegel_collection_new (tc, 0, 30);
  while (hegel_collection_more (tc, c)) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int op = hegel_draw_int (tc, 0, OP_N - 1);
    unsigned ctr = (unsigned) hegel_draw_int (tc, 0, 3);
    unsigned val = (unsigned) hegel_draw_int (tc, 0, 0x1ffff);
    unsigned mode = (unsigned) hegel_draw_int (tc, 0, 15);
    hegel_stop_span (tc, 0);

    int ok_ctr = ctr <= 2;
    int ok_val = val <= 0xffff;
    int ok_mode = mode <= (I8254_MODE5 | I8254_BCD);
    unsigned long acc0 = shim_bus_accesses;
    unsigned nmodes0 = ok_ctr ? M.c[ctr].nmodes : 0;
    unsigned nloads0 = ok_ctr ? M.c[ctr].nloads : 0;
    int r;
    unsigned got;

    switch (op) {
    case OP_SET_MODE:
      snprintf (buf, sizeof buf, "set_mode(%u, 0x%x)", ctr, mode);
      hegel_note (tc, buf);
      r = comedi_8254_set_mode (ch.t, ctr, mode);
      if (!ok_ctr || !ok_mode) {
        HEGEL_ASSERT (r == -EINVAL, "%s: returned %d", buf, r);
        HEGEL_ASSERT (shim_bus_accesses == acc0, "%s: rejected but touched the bus", buf);
      } else {
        HEGEL_ASSERT (r == 0, "%s: returned %d", buf, r);
        HEGEL_ASSERT (M.c[ctr].nmodes == nmodes0 + 1 && M.c[ctr].ctrl == (0x30 | mode),
                      "%s: control now 0x%02x", buf, M.c[ctr].ctrl);
      }
      break;
    case OP_WRITE:
      snprintf (buf, sizeof buf, "write(%u, 0x%x)", ctr, val);
      hegel_note (tc, buf);
      comedi_8254_write (ch.t, ctr, val);
      if (!ok_ctr || !ok_val)
        HEGEL_ASSERT (shim_bus_accesses == acc0, "%s: invalid but touched the bus", buf);
      else
        HEGEL_ASSERT (M.c[ctr].nloads == nloads0 + 1 && M.c[ctr].ce == val,
                      "%s: counter count 0x%x (%u loads)", buf, M.c[ctr].ce, M.c[ctr].nloads);
      break;
    case OP_READ:
      snprintf (buf, sizeof buf, "read(%u)", ctr);
      hegel_note (tc, buf);
      got = comedi_8254_read (ch.t, ctr);
      if (!ok_ctr) {
        HEGEL_ASSERT (got == 0 && shim_bus_accesses == acc0, "%s: got 0x%x, bus touched %lu",
                      buf, got, shim_bus_accesses - acc0);
      } else {
        HEGEL_ASSERT (got == (M.c[ctr].ce & 0xffff), "%s: got 0x%x, count is 0x%x", buf, got,
                      M.c[ctr].ce);
        HEGEL_ASSERT (!M.c[ctr].latched, "%s: latch left pending", buf);
      }
      break;
    case OP_STATUS:
      snprintf (buf, sizeof buf, "status(%u)", ctr);
      hegel_note (tc, buf);
      got = comedi_8254_status (ch.t, ctr);
      if (!ok_ctr) {
        HEGEL_ASSERT (got == 0 && shim_bus_accesses == acc0, "%s: got 0x%x", buf, got);
      } else {
        unsigned want = (unsigned) (M.c[ctr].out << 7) | (unsigned) (M.c[ctr].null_count << 6)
                        | M.c[ctr].ctrl;
        HEGEL_ASSERT (got == want, "%s: got 0x%02x, chip status 0x%02x", buf, got, want);
      }
      break;
    default:
      snprintf (buf, sizeof buf, "load(%u, 0x%x, mode 0x%x)", ctr, val, mode);
      hegel_note (tc, buf);
      r = comedi_8254_load (ch.t, ctr, val, mode);
      if (!ok_ctr || !ok_val || !ok_mode) {
        HEGEL_ASSERT (r == -EINVAL, "%s: returned %d", buf, r);
        HEGEL_ASSERT (shim_bus_accesses == acc0, "%s: rejected but touched the bus", buf);
      } else {
        HEGEL_ASSERT (r == 0, "%s: returned %d", buf, r);
        HEGEL_ASSERT (M.c[ctr].ctrl == (0x30 | mode) && M.c[ctr].ce == val,
                      "%s: control 0x%02x count 0x%x", buf, M.c[ctr].ctrl, M.c[ctr].ce);
      }
      break;
    }
    HEGEL_ASSERT (!M.bad, "%s: %s", buf, M.bad_msg);
  }
  hegel_collection_free (tc, c);
  kfree (ch.t);
}

int main (void)
{
  hegel_run_test_n (test_8254_regio, 1000);
  return 0;
}
